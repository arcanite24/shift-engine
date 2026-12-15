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
    var sh_u: f32;
    var local_128: f32;
    var sh_t: f32;
    var sh_amb_tint: vec3<f32>;
    var local_129: f32;
    var car_ibl_amb: f32;
    var skip_inst_glass_lights: bool;
    var local_130: i32;
    var local_131: i32;
    var hl_cap: i32;
    var hl_count: i32;
    var hl_night: f32;
    var local_132: f32;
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
    var local_133: i32;
    var dyn_cap: i32;
    var dyn_count: i32;
    var dyn_diff: vec3<f32> = vec3(0f);
    var std_pow: f32;
    var local_134: f32;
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
    var local_135: f32;
    var dyn_day_atten: f32;
    var lcol: vec3<f32>;
    var spec_s: f32;
    var H_l: vec3<f32>;
    var nh_l: f32;
    var local_136: f32;
    var damp: f32;
    var fill: vec3<f32>;
    var colour_2: vec3<f32>;
    var u_lo: f32 = 0.338f;
    var u_hi: f32 = 0.662f;
    var mir_mode: u32;
    var u_loc: f32 = 0.5f;
    var v_loc: f32 = 0.5f;
    var muv_3: vec2<f32>;
    var local_137: vec3<f32>;
    var n_coat: vec3<f32>;
    var peel_fade: f32;
    var an_p: vec3<f32>;
    var local_138: vec2<f32>;
    var local_139: vec2<f32>;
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
    var local_140: f32;
    var f0_ratio: f32;
    var local_141: f32;
    var F0_coat: f32;
    var omv_c: f32;
    var omv_c2_: f32;
    var oml_c: f32;
    var oml_c2_: f32;
    var local_142: f32;
    var coat_fres_v: f32;
    var F_coat_v: f32;
    var F_coat_l: f32;
    var up_coat: f32;
    var local_143: f32;
    var mat_cc_scale: f32;
    var local_144: f32;
    var local_145: f32;
    var coat_env_scale: f32;
    var local_146: f32;
    var local_147: f32;
    var coat_env_lod: f32;
    var local_148: vec3<f32>;
    var coat_refl: vec3<f32>;
    var local_149: f32;
    var local_150: f32;
    var coat_rough: f32;
    var coat_spec_scale: f32;
    var coat_ggx: f32;
    var local_151: f32;
    var xml_spec1_: f32;
    var coat_spec: vec3<f32>;
    var base_atten_direct: f32;
    var base_atten_ibl: f32;
    var paint_drive_atten: f32 = 1f;
    var lower_ao: f32;
    var sun_face: f32;
    var basecoat: vec3<f32>;
    var local_152: vec3<f32>;
    var met_cube: vec3<f32>;
    var local_153: vec4<f32>;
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
    var local_154: vec3<f32>;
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
    var local_155: f32;
    var rotor_r: f32;
    var pad_ring: f32;
    var is_rear_rotor: bool;
    var front_h: f32;
    var local_156: f32;
    var rear_h: f32;
    var local_157: f32;
    var reflection: vec3<f32>;
    var omv_std: f32;
    var omv_std2_: f32;
    var fresnel: f32;
    var specular_colour: vec3<f32>;
    var env_gain: f32;
    var local_158: f32;
    var local_159: f32;
    var local_160: f32;
    var local_161: vec3<f32>;
    var reflection_1: vec3<f32>;
    var spec_exp: f32;
    var spec_gain: f32;
    var spec_pow_v: f32;
    var local_162: f32;
    var local_163: vec3<f32>;
    var highlight: vec3<f32>;
    var nh2_: f32;
    var rubber_spec: f32;
    var rubber_rim: f32;
    var local_164: vec3<f32>;
    var tyre_env: vec3<f32>;
    var out_a: f32;
    var post_premul: bool = false;
    var local_165: f32;
    var local_166: f32;
    var local_167: f32;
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
                    let _e803 = t1_;
                    base = _e803.xyz;
                }
            }
            let _e805 = kAllowOpaqueMats;
            let _e806 = klass;
            if (_e805 && (_e806 == kPaint)) {
                {
                    let _e809 = draw_tint;
                    paint_col = _e809.xyz;
                    let _e812 = kIsInstPass;
                    let _e813 = flags;
                    is_inst_paint = (_e812 || ((_e813 & kFlagInstanced) != 0u));
                    let _e819 = is_inst_paint;
                    let _e821 = v_instance_1;
                    let _e825 = global.car_instances[_e821].lamp_rgb[0];
                    if (_e819 && (_e825.w > 0.5f)) {
                        {
                            let _e831 = v_instance_1;
                            let _e835 = global.car_instances[_e831].lamp_rgb[0];
                            paint_col = _e835.xyz;
                        }
                    }
                    let _e837 = is_inst_paint;
                    if _e837 {
                        let _e838 = v_instance_1;
                        let _e840 = global.car_instances[_e838];
                        local_59 = _e840.stripe.w;
                    } else {
                        local_59 = 0f;
                    }
                    let _e845 = local_59;
                    inst_fin_enc = _e845;
                    let _e847 = kIsInstPass;
                    let _e849 = flags;
                    let _e854 = frame;
                    let _e862 = submat;
                    let _e866 = submat;
                    let _e870 = submat;
                    let _e875 = frame.region_finish[(_e870 - 1u)];
                    use_reg = ((((!(_e847) && (((_e849 & kFlagInstanced) == 0u) || (!(kDriveMode) && (_e854.drive.w < 0.5f)))) && (_e862 >= 1u)) && (_e866 <= 3u)) && (_e875.w > 0.5f));
                    let _e881 = use_reg;
                    if _e881 {
                        let _e882 = submat;
                        let _e887 = frame.region_finish[(_e882 - 1u)];
                        local_60 = _e887;
                    } else {
                        let _e888 = frame;
                        local_60 = _e888.paint_finish;
                    }
                    let _e891 = local_60;
                    reg_fin = _e891;
                    let _e893 = use_reg;
                    if _e893 {
                        let _e894 = submat;
                        let _e899 = frame.region_two_tone[(_e894 - 1u)];
                        local_61 = _e899;
                    } else {
                        let _e900 = frame;
                        local_61 = _e900.paint_two_tone;
                    }
                    let _e903 = local_61;
                    reg_tt = _e903;
                    let _e905 = kIsInstPass;
                    if _e905 {
                        let _e906 = inst_fin_enc;
                        if (_e906 > 0.5f) {
                            let _e909 = inst_fin_enc;
                            local_64 = (i32((_e909 + 0.5f)) - 1i);
                        } else {
                            let _e915 = draw;
                            if (_e915.params.w > 0.5f) {
                                let _e920 = draw;
                                local_63 = (i32((_e920.params.w + 0.5f)) - 1i);
                            } else {
                                let _e928 = flags;
                                if ((_e928 & kFlagMetallic) != 0u) {
                                    local_62 = 1i;
                                } else {
                                    local_62 = 0i;
                                }
                                let _e935 = local_62;
                                local_63 = _e935;
                            }
                            let _e937 = local_63;
                            local_64 = _e937;
                        }
                        let _e939 = local_64;
                        local_70 = _e939;
                    } else {
                        let _e940 = use_reg;
                        if _e940 {
                            let _e941 = reg_fin;
                            local_69 = i32((_e941.x + 0.5f));
                        } else {
                            let _e946 = draw;
                            if (_e946.params.w > 0.5f) {
                                let _e951 = draw;
                                local_68 = (i32((_e951.params.w + 0.5f)) - 1i);
                            } else {
                                let _e959 = flags;
                                let _e964 = frame;
                                if (((_e959 & kFlagInstanced) == 0u) || (!(kDriveMode) && (_e964.drive.w < 0.5f))) {
                                    let _e971 = frame;
                                    local_67 = i32((_e971.paint_finish.x + 0.5f));
                                } else {
                                    let _e977 = inst_fin_enc;
                                    if (_e977 > 0.5f) {
                                        let _e980 = inst_fin_enc;
                                        local_66 = (i32((_e980 + 0.5f)) - 1i);
                                    } else {
                                        let _e986 = flags;
                                        if ((_e986 & kFlagMetallic) != 0u) {
                                            local_65 = 1i;
                                        } else {
                                            local_65 = 0i;
                                        }
                                        let _e993 = local_65;
                                        local_66 = _e993;
                                    }
                                    let _e995 = local_66;
                                    local_67 = _e995;
                                }
                                let _e997 = local_67;
                                local_68 = _e997;
                            }
                            let _e999 = local_68;
                            local_69 = _e999;
                        }
                        let _e1001 = local_69;
                        local_70 = _e1001;
                    }
                    let _e1003 = local_70;
                    finish = _e1003;
                    let _e1005 = draw_tint;
                    xml_paint_scale = clamp(_e1005.w, 0.15f, 1.85f);
                    let _e1011 = finish;
                    if (_e1011 == 1i) {
                        {
                            flake_boost = 1f;
                            is_clearcoat = true;
                            paint_metallic = 1f;
                            paint_scale = 0.5f;
                            gloss = 0.94f;
                            reflectivity = 0.0465f;
                        }
                    } else {
                        let _e1020 = finish;
                        if (_e1020 == 2i) {
                            {
                                is_matte_paint = true;
                                let _e1024 = is_inst_paint;
                                let _e1026 = use_reg;
                                use_matte_ubo = (!(_e1024) && !(_e1026));
                                let _e1030 = use_matte_ubo;
                                if _e1030 {
                                    let _e1031 = frame;
                                    local_71 = clamp(_e1031.paint_shader_a.x, 1.05f, 2.6f);
                                } else {
                                    local_71 = 1.32f;
                                }
                                let _e1039 = local_71;
                                m_fidx = _e1039;
                                let _e1041 = use_matte_ubo;
                                if _e1041 {
                                    let _e1042 = frame;
                                    local_72 = clamp(_e1042.paint_shader_a.y, 0f, 1.2f);
                                } else {
                                    local_72 = 0.3f;
                                }
                                let _e1050 = local_72;
                                m_fscl = _e1050;
                                let _e1052 = use_matte_ubo;
                                if _e1052 {
                                    let _e1053 = frame;
                                    local_73 = clamp(_e1053.paint_shader_a.z, 0.05f, 1.2f);
                                } else {
                                    local_73 = 0.25f;
                                }
                                let _e1061 = local_73;
                                m_cube = _e1061;
                                let _e1063 = m_fidx;
                                let _e1066 = m_fidx;
                                m_f0_ = ((_e1063 - 1f) / (_e1066 + 1f));
                                let _e1071 = use_matte_ubo;
                                if _e1071 {
                                    let _e1072 = frame;
                                    local_74 = clamp(_e1072.paint_shader_b.y, 2f, 64f);
                                } else {
                                    local_74 = 12f;
                                }
                                let _e1080 = local_74;
                                m_p2_ = _e1080;
                                metal = 0.04f;
                                let _e1084 = m_p2_;
                                gloss = clamp((0.14f + (sqrt(_e1084) * 0.032f)), 0.14f, 0.42f);
                                let _e1092 = m_f0_;
                                let _e1093 = m_f0_;
                                let _e1095 = m_fscl;
                                let _e1099 = m_cube;
                                reflectivity = clamp(((((_e1092 * _e1093) * max(_e1095, 0.18f)) * max(_e1099, 0.2f)) * 1.4f), 0.012f, 0.065f);
                            }
                        } else {
                            let _e1108 = kIsInstPass;
                            let _e1110 = finish;
                            if (!(_e1108) && (_e1110 == 3i)) {
                                {
                                    let _e1115 = nv;
                                    let _e1116 = nv;
                                    sin2_t = (max((1f - (_e1115 * _e1116)), 0f) / 2.4025f);
                                    let _e1127 = sin2_t;
                                    cos_t = sqrt(max((1f - _e1127), 0f));
                                    let _e1133 = reg_fin;
                                    tt_scale = max(_e1133.y, 0.15f);
                                    let _e1138 = reg_fin;
                                    tt_bias = _e1138.z;
                                    let _e1141 = reg_tt;
                                    tt_pow = max(_e1141.w, 1f);
                                    let _e1147 = cos_t;
                                    let _e1149 = tt_pow;
                                    let _e1157 = tt_scale;
                                    let _e1162 = tt_bias;
                                    fres = clamp(((pow((1f - _e1147), clamp((_e1149 * 0.25f), 0.8f, 5f)) * (1.35f + (_e1157 * 2.2f))) + _e1162), 0f, 1f);
                                    let _e1168 = paint_col;
                                    let _e1169 = reg_tt;
                                    let _e1171 = fres;
                                    paint_col = mix(_e1168, _e1169.xyz, vec3(_e1171));
                                    flake_boost = 1.15f;
                                    is_clearcoat = true;
                                    paint_metallic = 1f;
                                    paint_scale = 0.5f;
                                    gloss = 0.95f;
                                    reflectivity = 0.0465f;
                                }
                            } else {
                                let _e1180 = finish;
                                if (_e1180 == 4i) {
                                    {
                                        metal = 0.94f;
                                        gloss = 0.97f;
                                        reflectivity = 0.72f;
                                    }
                                } else {
                                    let _e1186 = kIsInstPass;
                                    let _e1188 = finish;
                                    if (!(_e1186) && (_e1188 == 5i)) {
                                        {
                                            let _e1192 = n_6;
                                            an_c = abs(_e1192);
                                            let _e1195 = an_c;
                                            let _e1197 = an_c;
                                            let _e1200 = an_c;
                                            let _e1202 = an_c;
                                            if ((_e1195.y >= _e1197.x) && (_e1200.y >= _e1202.z)) {
                                                let _e1206 = v_local_pos_1;
                                                local_76 = _e1206.xz;
                                            } else {
                                                let _e1208 = an_c;
                                                let _e1210 = an_c;
                                                if (_e1208.x >= _e1210.z) {
                                                    let _e1213 = v_local_pos_1;
                                                    local_75 = _e1213.zy;
                                                } else {
                                                    let _e1215 = v_local_pos_1;
                                                    local_75 = _e1215.xy;
                                                }
                                                let _e1218 = local_75;
                                                local_76 = _e1218;
                                            }
                                            let _e1220 = local_76;
                                            cuv = _e1220;
                                            let _e1222 = flags;
                                            if ((_e1222 & kFlagCarbonTex) != 0u) {
                                                {
                                                    let _e1226 = cuv;
                                                    cf_uv = (_e1226 * 12f);
                                                    let _e1230 = cf_uv;
                                                    let _e1231 = textureSample(slot1_tex, slot1_smp, _e1230);
                                                    cf_tex = _e1231;
                                                    let _e1233 = cf_uv;
                                                    let _e1234 = textureSample(normal_map_tex, normal_map_smp, _e1233);
                                                    cf_nm = (((_e1234.xy * 2f) - vec2(1f)) * 0.85f);
                                                    let _e1245 = cf_nm;
                                                    let _e1246 = cf_nm;
                                                    cf_nz = sqrt(max((1f - dot(_e1245, _e1246)), 0.04f));
                                                    let _e1253 = T_frame;
                                                    let _e1254 = cf_nm;
                                                    let _e1257 = B_frame;
                                                    let _e1258 = cf_nm;
                                                    let _e1262 = n_6;
                                                    let _e1263 = cf_nz;
                                                    n_6 = normalize((((_e1253 * _e1254.x) + (_e1257 * _e1258.y)) + (_e1262 * _e1263)));
                                                    let _e1267 = view;
                                                    let _e1269 = n_6;
                                                    r = reflect(-(_e1267), _e1269);
                                                    let _e1271 = n_6;
                                                    let _e1272 = view;
                                                    nv = clamp(dot(_e1271, _e1272), 0f, 1f);
                                                    let _e1277 = paint_col;
                                                    let _e1280 = paint_col;
                                                    let _e1283 = cf_tex;
                                                    paint_col = mix((_e1277 * 0.22f), (_e1280 * 0.62f), vec3(_e1283.w));
                                                }
                                            } else {
                                                {
                                                    let _e1287 = v_local_pos_1;
                                                    let _e1291 = v_local_pos_1;
                                                    wuv = ((_e1287.xz * 55f) + (_e1291.yy * 55f));
                                                    let _e1297 = wuv;
                                                    let _e1300 = wuv;
                                                    weave = (sin(_e1297.x) * cos(_e1300.y));
                                                    let _e1305 = paint_col;
                                                    let _e1308 = paint_col;
                                                    let _e1313 = weave;
                                                    paint_col = mix((_e1305 * 0.22f), (_e1308 * 0.52f), vec3((0.5f + (0.5f * _e1313))));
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
                                        let _e1324 = kAllowFullSpecial;
                                        let _e1325 = finish;
                                        if (_e1324 && (_e1325 == 6i)) {
                                            {
                                                let _e1329 = v_local_pos_1;
                                                let _e1333 = v_local_pos_1;
                                                let _e1337 = fbm((_e1333.xz * 6f));
                                                ring = sin((((_e1329.z * 16f) + (_e1337 * 4f)) * 3.14159f));
                                                let _e1345 = paint_col;
                                                let _e1348 = paint_col;
                                                let _e1353 = ring;
                                                paint_col = mix((_e1345 * 0.45f), (_e1348 * 1.05f), vec3((0.5f + (0.5f * _e1353))));
                                                is_clearcoat = true;
                                                paint_metallic = 0f;
                                                paint_scale = 1f;
                                                gloss = 0.78f;
                                                reflectivity = 0.047f;
                                            }
                                        } else {
                                            let _e1363 = kAllowFullSpecial;
                                            let _e1364 = finish;
                                            if (_e1363 && (_e1364 == 7i)) {
                                                {
                                                    let _e1368 = v_local_pos_1;
                                                    let _e1372 = v_local_pos_1;
                                                    let _e1378 = fbm(((_e1368.xz * 3.2f) + vec2((_e1372.y * 2.4f))));
                                                    c1_ = _e1378;
                                                    let _e1380 = v_local_pos_1;
                                                    let _e1384 = v_local_pos_1;
                                                    let _e1393 = fbm((((_e1380.xz * 5.8f) - vec2((_e1384.y * 3.1f))) + vec2(7.3f)));
                                                    c2_ = _e1393;
                                                    let _e1395 = paint_col;
                                                    dark_c = (_e1395 * 0.3f);
                                                    let _e1399 = paint_col;
                                                    let _e1400 = reg_tt;
                                                    mid_c = mix(_e1399, _e1400.xyz, vec3(0.6f));
                                                    let _e1406 = c1_;
                                                    if (_e1406 < 0.42f) {
                                                        let _e1409 = dark_c;
                                                        local_78 = _e1409;
                                                    } else {
                                                        let _e1410 = c2_;
                                                        if (_e1410 > 0.56f) {
                                                            let _e1413 = mid_c;
                                                            local_77 = _e1413;
                                                        } else {
                                                            let _e1414 = paint_col;
                                                            local_77 = _e1414;
                                                        }
                                                        let _e1416 = local_77;
                                                        local_78 = _e1416;
                                                    }
                                                    let _e1418 = local_78;
                                                    paint_col = _e1418;
                                                    metal = 0f;
                                                    gloss = 0.18f;
                                                    reflectivity = 0.02f;
                                                }
                                            } else {
                                                {
                                                    is_clearcoat = true;
                                                    reflectivity = 0.047f;
                                                    gloss = 0.95f;
                                                    let _e1425 = flags;
                                                    if ((_e1425 & kFlagMetallic) != 0u) {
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
                    let _e1432 = use_reg;
                    let _e1434 = finish;
                    let _e1437 = finish;
                    let _e1441 = finish;
                    if (!(_e1432) && (((_e1434 == 0i) || (_e1437 == 1i)) || (_e1441 == 2i))) {
                        {
                            let _e1446 = kIsInstPass;
                            let _e1448 = flags;
                            if (!(_e1446) && ((_e1448 & kFlagInstanced) == 0u)) {
                                {
                                    let _e1453 = frame;
                                    m_scale = _e1453.paint_shader_d.y;
                                    let _e1457 = m_scale;
                                    if (_e1457 > 0.001f) {
                                        {
                                            let _e1460 = frame;
                                            m_pow = clamp(_e1460.paint_shader_c.w, 0.25f, 16f);
                                            let _e1467 = frame;
                                            m_bias = _e1467.paint_shader_d.x;
                                            let _e1472 = nv;
                                            let _e1474 = m_pow;
                                            let _e1476 = m_scale;
                                            let _e1478 = m_bias;
                                            m_t = clamp(((pow((1f - _e1472), _e1474) * _e1476) + _e1478), 0f, 1f);
                                            let _e1484 = paint_col;
                                            let _e1485 = frame;
                                            let _e1488 = m_t;
                                            let _e1490 = t0_;
                                            paint_col = mix(_e1484, _e1485.paint_shader_c.xyz, vec3((_e1488 * (1f - _e1490.w))));
                                        }
                                    }
                                }
                            } else {
                                let _e1496 = finish;
                                if (_e1496 == 1i) {
                                    {
                                        let _e1499 = paint_col;
                                        inst_flop = (_e1499 * vec3<f32>(0.58f, 0.6f, 0.68f));
                                        let _e1507 = nv;
                                        m_t_1 = clamp((pow((1f - _e1507), 3.2f) * 0.28f), 0f, 0.45f);
                                        let _e1517 = paint_col;
                                        let _e1518 = inst_flop;
                                        let _e1519 = m_t_1;
                                        let _e1521 = t0_;
                                        paint_col = mix(_e1517, _e1518, vec3((_e1519 * (1f - _e1521.w))));
                                    }
                                }
                            }
                        }
                    }
                    let _e1527 = flags;
                    if ((_e1527 & kFlagStripe) != 0u) {
                        let _e1531 = t0_;
                        let _e1533 = stripe_rgb;
                        local_79 = (_e1531.xyz * _e1533);
                    } else {
                        let _e1535 = t0_;
                        local_79 = _e1535.xyz;
                    }
                    let _e1538 = local_79;
                    texel = _e1538;
                    let _e1540 = paint_col;
                    let _e1541 = texel;
                    let _e1542 = t0_;
                    base = mix(_e1540, _e1541, vec3(_e1542.w));
                    let _e1546 = use_reg;
                    let _e1548 = draw;
                    let _e1554 = finish;
                    let _e1557 = finish;
                    let _e1561 = finish;
                    let _e1566 = xml_paint_scale;
                    if (((!(_e1546) && (_e1548.params.w <= 0.5f)) && (((_e1554 == 0i) || (_e1557 == 1i)) || (_e1561 == 2i))) && (abs((_e1566 - 1f)) > 0.01f)) {
                        {
                            let _e1573 = xml_paint_scale;
                            paint_scale = _e1573;
                        }
                    }
                    let _e1574 = paint_metallic;
                    let _e1576 = t0_;
                    paint_metallic = (_e1574 * (1f - _e1576.w));
                    let _e1580 = paint_scale;
                    let _e1582 = t0_;
                    paint_scale = mix(_e1580, 1f, _e1582.w);
                    let _e1585 = flags;
                    if ((_e1585 & kFlagRaceLivery) != 0u) {
                        {
                            let _e1589 = t0_;
                            base = _e1589.xyz;
                            paint_metallic = 0f;
                            paint_scale = 1f;
                        }
                    }
                    let _e1593 = kIsInstPass;
                    if !(_e1593) {
                        {
                            let _e1595 = flags;
                            let _e1599 = frame;
                            if (((_e1595 & kFlagLivery) != 0u) && (_e1599.options.z > 1.5f)) {
                                {
                                    let _e1605 = v_uv0_1;
                                    let _e1606 = textureSample(livery_tex, livery_smp, _e1605);
                                    liv = _e1606;
                                    let _e1608 = liv;
                                    let _e1611 = t0_;
                                    mask_a = (_e1608.w * (1f - _e1611.w));
                                    let _e1616 = base;
                                    let _e1617 = liv;
                                    let _e1619 = mask_a;
                                    base = mix(_e1616, _e1617.xyz, vec3(_e1619));
                                    let _e1622 = paint_metallic;
                                    let _e1624 = mask_a;
                                    paint_metallic = (_e1622 * (1f - (_e1624 * 0.85f)));
                                    let _e1629 = paint_scale;
                                    let _e1631 = mask_a;
                                    paint_scale = mix(_e1629, 1f, _e1631);
                                    let _e1633 = metal;
                                    let _e1635 = mask_a;
                                    metal = mix(_e1633, 0.04f, (_e1635 * 0.85f));
                                    let _e1639 = gloss;
                                    let _e1641 = mask_a;
                                    gloss = mix(_e1639, 0.9f, (_e1641 * 0.75f));
                                }
                            } else {
                                let _e1645 = flags;
                                let _e1649 = frame;
                                if (((_e1645 & kFlagLivery) != 0u) && (_e1649.options.z > 0.5f)) {
                                    {
                                        let _e1655 = base;
                                        let _e1661 = v_uv0_1;
                                        let _e1662 = textureSample(livery_tex, livery_smp, _e1661);
                                        let _e1666 = t0_;
                                        base = mix(_e1655, vec3<f32>(1f, 0f, 1f), vec3(((0.5f * _e1662.x) * (1f - _e1666.w))));
                                    }
                                }
                            }
                        }
                    }
                }
            } else {
                let _e1672 = kAllowOpaqueMats;
                let _e1673 = klass;
                if (_e1672 && (_e1673 == kCaliper)) {
                    {
                        let _e1676 = draw_tint;
                        let _e1678 = t0_;
                        let _e1680 = t0_;
                        base = mix(_e1676.xyz, _e1678.xyz, vec3(_e1680.w));
                        gloss = 0.65f;
                    }
                } else {
                    let _e1685 = kAllowOpaqueMats;
                    let _e1686 = klass;
                    if (_e1685 && (_e1686 == kLamp)) {
                        {
                            let _e1689 = flags;
                            if ((_e1689 & kFlagSlot1_) != 0u) {
                                let _e1693 = t1_;
                                local_80 = _e1693.xyz;
                            } else {
                                let _e1695 = t0_;
                                local_80 = _e1695.xyz;
                            }
                            let _e1698 = local_80;
                            base = _e1698;
                            let _e1699 = flags;
                            lamp_emissive = ((_e1699 & kFlagLampEmissive) != 0u);
                            let _e1704 = lamp_emissive;
                            if _e1704 {
                                local_81 = 0.3f;
                            } else {
                                local_81 = 0.14f;
                            }
                            let _e1708 = local_81;
                            reflectivity = _e1708;
                            let _e1709 = lamp_emissive;
                            if _e1709 {
                                local_82 = 0.85f;
                            } else {
                                local_82 = 0.62f;
                            }
                            let _e1713 = local_82;
                            gloss = _e1713;
                            let _e1714 = lamp_emissive;
                            if _e1714 {
                                local_83 = 0.5f;
                            } else {
                                local_83 = 0.35f;
                            }
                            let _e1718 = local_83;
                            metal = _e1718;
                            let _e1719 = lamp_emissive;
                            if !(_e1719) {
                                {
                                    let _e1721 = base;
                                    base = (_e1721 * 0.28f);
                                }
                            }
                            let _e1726 = kIsInstPass;
                            let _e1728 = flags;
                            if (!(_e1726) && ((_e1728 & kFlagInstanced) == 0u)) {
                                {
                                    let _e1733 = v_local_pos_1;
                                    is_front = (_e1733.z < 0f);
                                    let _e1738 = v_local_pos_1;
                                    is_left = (_e1738.x < 0f);
                                    let _e1743 = is_front;
                                    if _e1743 {
                                        let _e1744 = is_left;
                                        if _e1744 {
                                            let _e1745 = frame;
                                            local_84 = _e1745.damage_corners.x;
                                        } else {
                                            let _e1748 = frame;
                                            local_84 = _e1748.damage_corners.y;
                                        }
                                        let _e1752 = local_84;
                                        local_86 = _e1752;
                                    } else {
                                        let _e1753 = is_left;
                                        if _e1753 {
                                            let _e1754 = frame;
                                            local_85 = _e1754.damage_corners.z;
                                        } else {
                                            let _e1757 = frame;
                                            local_85 = _e1757.damage_corners.w;
                                        }
                                        let _e1761 = local_85;
                                        local_86 = _e1761;
                                    }
                                    let _e1763 = local_86;
                                    corner_dmg = _e1763;
                                    let _e1765 = corner_dmg;
                                    let _e1768 = frame;
                                    if ((_e1765 <= 0.001f) && (_e1768.damage_dirt.w > 0.01f)) {
                                        {
                                            let _e1776 = v_local_pos_1;
                                            let _e1780 = frame;
                                            lf = (smoothstep(0.55f, 1.75f, -(_e1776.z)) * _e1780.damage_zones.x);
                                            let _e1787 = v_local_pos_1;
                                            let _e1790 = frame;
                                            lr = (smoothstep(0.55f, 1.75f, _e1787.z) * _e1790.damage_zones.y);
                                            let _e1797 = v_local_pos_1;
                                            let _e1801 = frame;
                                            ll = (smoothstep(0.35f, 0.88f, -(_e1797.x)) * _e1801.damage_zones.z);
                                            let _e1808 = v_local_pos_1;
                                            let _e1811 = frame;
                                            lri = (smoothstep(0.35f, 0.88f, _e1808.x) * _e1811.damage_zones.w);
                                            let _e1816 = lf;
                                            let _e1817 = lr;
                                            let _e1821 = ll;
                                            let _e1822 = lri;
                                            let _e1830 = frame;
                                            corner_dmg = (clamp(((max(_e1816, _e1817) * 0.72f) + (max(_e1821, _e1822) * 0.35f)), 0f, 1f) * _e1830.damage_dirt.w);
                                        }
                                    }
                                    let _e1834 = corner_dmg;
                                    if (_e1834 >= 0.45f) {
                                        {
                                            let _e1839 = corner_dmg;
                                            shatter = smoothstep(0.45f, 0.78f, _e1839);
                                            lamp_alive = 0f;
                                            let _e1843 = base;
                                            let _e1846 = shatter;
                                            base = (_e1843 * mix(0.55f, 0.25f, _e1846));
                                            let _e1849 = gloss;
                                            let _e1852 = shatter;
                                            gloss = (_e1849 * mix(0.45f, 0.18f, _e1852));
                                        }
                                    } else {
                                        let _e1855 = corner_dmg;
                                        if (_e1855 > 0.22f) {
                                            {
                                                let _e1862 = corner_dmg;
                                                lamp_alive = mix(1f, 0.65f, smoothstep(0.22f, 0.45f, _e1862));
                                            }
                                        }
                                    }
                                }
                            }
                            let _e1865 = flags;
                            if ((_e1865 & kFlagLampEmissive) != 0u) {
                                {
                                    let _e1869 = base;
                                    let _e1871 = base;
                                    let _e1873 = base;
                                    peak = max(_e1869.x, max(_e1871.y, _e1873.z));
                                    let _e1882 = peak;
                                    lens_detail = mix(0.65f, 1.3f, smoothstep(0.02f, 0.6f, _e1882));
                                    let _e1888 = nv;
                                    ang = (0.65f + (0.35f * pow(_e1888, 0.85f)));
                                    let _e1896 = frame;
                                    lamp_hdr_gain = mix(1.85f, 3.15f, clamp(_e1896.sky_color.w, 0f, 1f));
                                    let _e1904 = draw_tint;
                                    let _e1906 = lens_detail;
                                    let _e1908 = ang;
                                    if kLinearOut {
                                        let _e1910 = lamp_hdr_gain;
                                        local_87 = _e1910;
                                    } else {
                                        local_87 = 0.95f;
                                    }
                                    let _e1913 = local_87;
                                    let _e1915 = lamp_alive;
                                    emissive = ((((_e1904.xyz * _e1906) * _e1908) * _e1913) * _e1915);
                                }
                            }
                        }
                    } else {
                        let _e1917 = kAllowOpaqueMats;
                        let _e1918 = klass;
                        let _e1920 = kAllowFullSpecial;
                        let _e1921 = klass;
                        if (_e1917 && ((_e1918 == kInterior) || (_e1920 && (_e1921 == kGauge)))) {
                            {
                                let _e1926 = flags;
                                if ((_e1926 & kFlagSlot1_) != 0u) {
                                    let _e1930 = t1_;
                                    local_88 = _e1930.xyz;
                                } else {
                                    let _e1932 = t0_;
                                    local_88 = _e1932.xyz;
                                }
                                let _e1935 = local_88;
                                base = _e1935;
                                let _e1936 = frame;
                                head_amt = clamp(_e1936.cockpit_mfd_ext.w, 0f, 1f);
                                let _e1943 = frame;
                                gauge_scale = clamp((_e1943.paint_shader_d.w / 3f), 0f, 3f);
                                let _e1954 = frame;
                                let _e1957 = frame;
                                gauge_night_atten = mix(1f, 0.12f, clamp(max(_e1954.sky_color.w, _e1957.ground_color.w), 0f, 1f));
                                let _e1966 = kAllowFullSpecial;
                                let _e1967 = submat;
                                if (_e1966 && (_e1967 == 15u)) {
                                    {
                                        let _e1975 = base;
                                        base = mix(vec3<f32>(0.78f, 0.12f, 0.025f), _e1975, vec3(0.25f));
                                        let _e1979 = flags;
                                        if ((_e1979 & kFlagLampEmissive) != 0u) {
                                            let _e1983 = draw_tint;
                                            let _e1985 = draw_tint;
                                            let _e1987 = draw_tint;
                                            local_89 = (max(_e1983.x, max(_e1985.y, _e1987.z)) * 0.35f);
                                        } else {
                                            let _e1993 = head_amt;
                                            let _e1994 = gauge_scale;
                                            local_89 = (_e1993 * _e1994);
                                        }
                                        let _e1997 = local_89;
                                        needle_emit = _e1997;
                                        let _e2003 = needle_emit;
                                        if kLinearOut {
                                            local_90 = 0.85f;
                                        } else {
                                            local_90 = 0.65f;
                                        }
                                        let _e2008 = local_90;
                                        let _e2010 = gauge_night_atten;
                                        emissive = (((vec3<f32>(0.95f, 0.18f, 0.04f) * _e2003) * _e2008) * _e2010);
                                        gloss = 0.35f;
                                    }
                                } else {
                                    let _e2013 = kAllowFullSpecial;
                                    let _e2014 = submat;
                                    if (_e2013 && (_e2014 == 16u)) {
                                        {
                                            let _e2018 = draw;
                                            let _e2023 = draw;
                                            if ((_e2018.uv1_.y > 0.01f) && (_e2023.uv1_.w > 0.01f)) {
                                                let _e2029 = v_local_pos_1;
                                                let _e2031 = draw;
                                                let _e2035 = draw;
                                                local_91 = clamp(((_e2029.xy - _e2031.uv1_.xz) * _e2035.uv1_.yw), vec2(0f), vec2(1f));
                                            } else {
                                                let _e2044 = v_uv0_1;
                                                local_91 = clamp(_e2044, vec2(0f), vec2(1f));
                                            }
                                            let _e2051 = local_91;
                                            muv_2 = _e2051;
                                            let _e2053 = muv_2;
                                            let _e2054 = eval_cockpit_mfd(_e2053);
                                            mfd_lit = _e2054;
                                            let _e2060 = mfd_lit;
                                            base = (vec3<f32>(0.015f, 0.022f, 0.032f) + (_e2060 * 0.15f));
                                            if kLinearOut {
                                                local_92 = 0.72f;
                                            } else {
                                                local_92 = 0.65f;
                                            }
                                            let _e2067 = local_92;
                                            let _e2068 = gauge_night_atten;
                                            mfd_gain = (_e2067 * _e2068);
                                            let _e2071 = mfd_lit;
                                            let _e2072 = mfd_gain;
                                            emissive = (_e2071 * _e2072);
                                            gloss = 0.88f;
                                            reflectivity = 0.06f;
                                        }
                                    } else {
                                        let _e2076 = kAllowFullSpecial;
                                        let _e2077 = submat;
                                        if (_e2076 && (_e2077 == 17u)) {
                                            {
                                                let _e2081 = flags;
                                                if ((_e2081 & kFlagNoSlot0_) == 0u) {
                                                    let _e2085 = t0_;
                                                    local_93 = (_e2085.xyz * 0.35f);
                                                } else {
                                                    local_93 = vec3<f32>(0.015f, 0.016f, 0.018f);
                                                }
                                                let _e2094 = local_93;
                                                dial_bg = _e2094;
                                                let _e2096 = flags;
                                                if ((_e2096 & kFlagSlot1_) != 0u) {
                                                    let _e2100 = t1_;
                                                    local_94 = _e2100.xyz;
                                                } else {
                                                    local_94 = vec3(0f);
                                                }
                                                let _e2105 = local_94;
                                                mark = _e2105;
                                                let _e2107 = dial_bg;
                                                let _e2108 = mark;
                                                base = max(_e2107, (_e2108 * 0.58f));
                                                let _e2112 = flags;
                                                if ((_e2112 & kFlagLampEmissive) != 0u) {
                                                    let _e2116 = draw_tint;
                                                    let _e2118 = draw_tint;
                                                    let _e2120 = draw_tint;
                                                    local_95 = (max(_e2116.x, max(_e2118.y, _e2120.z)) * 0.38f);
                                                } else {
                                                    let _e2126 = head_amt;
                                                    let _e2127 = gauge_scale;
                                                    local_95 = (_e2126 * _e2127);
                                                }
                                                let _e2130 = local_95;
                                                dial_emit = _e2130;
                                                let _e2132 = mark;
                                                let _e2133 = dial_emit;
                                                if kLinearOut {
                                                    local_96 = 1.15f;
                                                } else {
                                                    local_96 = 0.9f;
                                                }
                                                let _e2138 = local_96;
                                                let _e2140 = gauge_night_atten;
                                                emissive = (((_e2132 * _e2133) * _e2138) * _e2140);
                                                gloss = 0.32f;
                                            }
                                        } else {
                                            let _e2143 = kAllowFullSpecial;
                                            let _e2145 = klass;
                                            if (!(_e2143) || (_e2145 == kInterior)) {
                                                {
                                                    let _e2148 = flags;
                                                    if ((_e2148 & kFlagSlot1_) != 0u) {
                                                        {
                                                            let _e2152 = t1_;
                                                            let _e2154 = draw_tint;
                                                            base = (_e2152.xyz * _e2154.xyz);
                                                        }
                                                    } else {
                                                        {
                                                            let _e2157 = submat;
                                                            if (_e2157 == 5u) {
                                                                local_97 = vec3<f32>(0.24f, 0.25f, 0.27f);
                                                            } else {
                                                                local_97 = vec3<f32>(0.045f, 0.048f, 0.052f);
                                                            }
                                                            let _e2169 = local_97;
                                                            fallback_col = _e2169;
                                                            let _e2171 = fallback_col;
                                                            let _e2172 = draw_tint;
                                                            base = (_e2171 * _e2172.xyz);
                                                        }
                                                    }
                                                    let _e2175 = submat;
                                                    if (_e2175 == 5u) {
                                                        {
                                                            metal = 0.35f;
                                                            gloss = 0.4f;
                                                            reflectivity = 0.08f;
                                                        }
                                                    } else {
                                                        let _e2181 = submat;
                                                        if (_e2181 == 19u) {
                                                            {
                                                                gloss = 0.62f;
                                                                reflectivity = 0.05f;
                                                            }
                                                        } else {
                                                            let _e2186 = submat;
                                                            if (_e2186 == 23u) {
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
                                                    let _e2193 = flags;
                                                    if ((_e2193 & kFlagSlot1_) != 0u) {
                                                        {
                                                            let _e2199 = t1_;
                                                            surround_a = smoothstep(0.15f, 0.55f, _e2199.w);
                                                            let _e2205 = t1_;
                                                            let _e2207 = t1_;
                                                            let _e2215 = t1_;
                                                            let _e2221 = t1_;
                                                            mint_excess = ((smoothstep(0.04f, 0.16f, (_e2205.y - (_e2207.x * 1.08f))) * smoothstep(0.12f, 0.26f, _e2215.y)) * smoothstep(0.08f, 0.22f, _e2221.z));
                                                            let _e2226 = surround_a;
                                                            let _e2228 = mint_excess;
                                                            keep_dial = (_e2226 * (1f - (_e2228 * 0.94f)));
                                                            let _e2238 = base;
                                                            let _e2239 = keep_dial;
                                                            base = mix(vec3<f32>(0.01f, 0.012f, 0.014f), _e2238, vec3(_e2239));
                                                            let _e2242 = flags;
                                                            if ((_e2242 & kFlagLampEmissive) != 0u) {
                                                                {
                                                                    let _e2246 = base;
                                                                    let _e2247 = draw_tint;
                                                                    let _e2250 = keep_dial;
                                                                    let _e2252 = gauge_night_atten;
                                                                    emissive = (((_e2246 * _e2247.xyz) * _e2250) * _e2252);
                                                                }
                                                            }
                                                        }
                                                    } else {
                                                        let _e2254 = flags;
                                                        if ((_e2254 & kFlagLampEmissive) != 0u) {
                                                            {
                                                                let _e2258 = base;
                                                                let _e2259 = draw_tint;
                                                                let _e2262 = gauge_night_atten;
                                                                emissive = ((_e2258 * _e2259.xyz) * _e2262);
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
                            let _e2265 = kAllowOpaqueMats;
                            let _e2266 = klass;
                            if (_e2265 && (_e2266 == kTyre)) {
                                {
                                    let _e2269 = flags;
                                    if ((_e2269 & kFlagSlot1_) != 0u) {
                                        let _e2273 = t1_;
                                        local_98 = _e2273.xyz;
                                    } else {
                                        local_98 = vec3(0.035f);
                                    }
                                    let _e2278 = local_98;
                                    base = _e2278;
                                    let _e2281 = kIsInstPass;
                                    let _e2283 = flags;
                                    if (!(_e2281) && ((_e2283 & kFlagInstanced) == 0u)) {
                                        {
                                            let _e2288 = frame;
                                            tyre_dirt_amt = _e2288.damage_dirt.y;
                                        }
                                    } else {
                                        let _e2291 = kIsInstPass;
                                        let _e2292 = flags;
                                        if (_e2291 || ((_e2292 & kFlagInstanced) != 0u)) {
                                            {
                                                let _e2297 = v_instance_1;
                                                let _e2299 = global.car_instances[_e2297];
                                                td_bits = u32(round(max(_e2299.pad.w, 0f)));
                                                let _e2307 = td_bits;
                                                tyre_dirt_amt = (f32(((_e2307 >> 8u) & 255u)) * 0.003921569f);
                                            }
                                        }
                                    }
                                    let _e2317 = tyre_dirt_amt;
                                    if (_e2317 > 0.01f) {
                                        {
                                            let _e2320 = kIsPlayerDrive;
                                            let _e2321 = kIsInstPass;
                                            if (_e2320 || _e2321) {
                                                let _e2325 = v_local_pos_1;
                                                let _e2329 = v_local_pos_1;
                                                let _e2336 = v_local_pos_1;
                                                local_99 = (0.5f + ((0.5f * sin(((_e2325.y * 34f) + (_e2329.z * 29f)))) * cos((_e2336.x * 23f))));
                                            } else {
                                                let _e2343 = v_local_pos_1;
                                                let _e2347 = v_local_pos_1;
                                                let _e2351 = v_local_pos_1;
                                                let _e2358 = fbm(((_e2343.yz * 18f) + vec2<f32>((_e2347.x * 14f), (-(_e2351.x) * 11f))));
                                                local_99 = _e2358;
                                            }
                                            let _e2360 = local_99;
                                            mud_n = _e2360;
                                            let _e2362 = tyre_dirt_amt;
                                            let _e2365 = mud_n;
                                            mud = clamp((_e2362 * (0.55f + (0.65f * _e2365))), 0f, 0.88f);
                                            let _e2373 = base;
                                            let _e2378 = mud;
                                            base = mix(_e2373, vec3<f32>(0.16f, 0.11f, 0.065f), vec3(_e2378));
                                        }
                                    }
                                    reflectivity = 0.035f;
                                    gloss = 0.18f;
                                }
                            } else {
                                let _e2383 = kAllowOpaqueMats;
                                let _e2384 = kIsGlassBlend;
                                let _e2386 = klass;
                                if ((_e2383 || _e2384) && (_e2386 == kRim)) {
                                    {
                                        let _e2389 = submat;
                                        if (_e2389 == 1u) {
                                            local_104 = vec3<f32>(0.76f, 0.78f, 0.82f);
                                        } else {
                                            let _e2396 = submat;
                                            if (_e2396 == 2u) {
                                                local_103 = vec3<f32>(0.055f, 0.06f, 0.065f);
                                            } else {
                                                let _e2403 = submat;
                                                let _e2406 = submat;
                                                if ((_e2403 == 3u) || (_e2406 == 13u)) {
                                                    local_102 = vec3<f32>(0.36f, 0.37f, 0.39f);
                                                } else {
                                                    let _e2414 = submat;
                                                    if (_e2414 == 14u) {
                                                        local_101 = vec3<f32>(0.14f, 0.145f, 0.155f);
                                                    } else {
                                                        let _e2421 = submat;
                                                        if (_e2421 == 4u) {
                                                            local_100 = vec3<f32>(0.46f, 0.48f, 0.52f);
                                                        } else {
                                                            local_100 = vec3<f32>(0.56f, 0.58f, 0.62f);
                                                        }
                                                        let _e2433 = local_100;
                                                        local_101 = _e2433;
                                                    }
                                                    let _e2435 = local_101;
                                                    local_102 = _e2435;
                                                }
                                                let _e2437 = local_102;
                                                local_103 = _e2437;
                                            }
                                            let _e2439 = local_103;
                                            local_104 = _e2439;
                                        }
                                        let _e2441 = local_104;
                                        rim_default = _e2441;
                                        let _e2443 = kIsInstPass;
                                        let _e2445 = frame;
                                        let _e2451 = flags;
                                        if ((!(_e2443) && (_e2445.rim_shader.w > 0.5f)) && ((_e2451 & kFlagInstanced) == 0u)) {
                                            let _e2456 = frame;
                                            local_105 = _e2456.rim_tint_dirt.xyz;
                                        } else {
                                            local_105 = vec3(1f);
                                        }
                                        let _e2462 = local_105;
                                        rim_xml_tint = _e2462;
                                        let _e2464 = submat;
                                        let _e2467 = submat;
                                        let _e2471 = submat;
                                        let _e2475 = submat;
                                        is_brake_or_hub = ((((_e2464 == 3u) || (_e2467 == 4u)) || (_e2471 == 13u)) || (_e2475 == 14u));
                                        let _e2480 = is_brake_or_hub;
                                        let _e2482 = submat;
                                        let _e2486 = flags;
                                        is_rim_painted = ((!(_e2480) && (_e2482 != 2u)) && ((_e2486 & kFlagRimPaint) != 0u));
                                        let _e2492 = is_rim_painted;
                                        if _e2492 {
                                            let _e2493 = draw_tint;
                                            let _e2495 = rim_xml_tint;
                                            local_106 = (_e2493.xyz * _e2495);
                                        } else {
                                            let _e2497 = rim_default;
                                            local_106 = _e2497;
                                        }
                                        let _e2499 = local_106;
                                        rim_paint = _e2499;
                                        let _e2501 = draw;
                                        wblur = clamp(_e2501.params.w, 0f, 1f);
                                        let _e2508 = kAllowOpaqueMats;
                                        let _e2509 = kIsGlassBlend;
                                        if (_e2508 || _e2509) {
                                            {
                                                let _e2511 = flags;
                                                if ((_e2511 & kFlagNoSlot0_) == 0u) {
                                                    {
                                                        let _e2515 = is_brake_or_hub;
                                                        if _e2515 {
                                                            {
                                                                let _e2516 = rim_default;
                                                                let _e2517 = t0_;
                                                                let _e2519 = t0_;
                                                                base = mix(_e2516, _e2517.xyz, vec3(_e2519.w));
                                                            }
                                                        } else {
                                                            let _e2523 = is_rim_painted;
                                                            if _e2523 {
                                                                {
                                                                    let _e2524 = t0_;
                                                                    luma_ao = clamp(((dot(_e2524.xyz, vec3<f32>(0.2126f, 0.7152f, 0.0722f)) * 1.45f) + 0.12f), 0.2f, 1.15f);
                                                                    let _e2539 = rim_paint;
                                                                    let _e2540 = luma_ao;
                                                                    let _e2542 = t0_;
                                                                    let _e2544 = t0_;
                                                                    base = mix((_e2539 * _e2540), _e2542.xyz, vec3(_e2544.w));
                                                                }
                                                            } else {
                                                                {
                                                                    let _e2548 = t0_;
                                                                    let _e2550 = rim_xml_tint;
                                                                    base = (_e2548.xyz * _e2550);
                                                                }
                                                            }
                                                        }
                                                    }
                                                } else {
                                                    {
                                                        let _e2552 = rim_paint;
                                                        base = _e2552;
                                                    }
                                                }
                                                let _e2553 = kIsGlassBlend;
                                                let _e2554 = flags;
                                                let _e2559 = wblur;
                                                if ((_e2553 && ((_e2554 & kFlagHasBlurMesh) != 0u)) && (_e2559 > 0.35f)) {
                                                    {
                                                        let _e2566 = wblur;
                                                        alpha_2 = clamp((1f - smoothstep(0.35f, 0.85f, _e2566)), 0f, 1f);
                                                        is_fading_spoke = true;
                                                    }
                                                }
                                                let _e2573 = kAllowOpaqueMats;
                                                let _e2576 = kIsInstPass;
                                                let _e2579 = flags;
                                                let _e2584 = wblur;
                                                let _e2588 = flags;
                                                if (((((_e2573 && !(kMobileFast)) && !(_e2576)) && ((_e2579 & kFlagHasBlurMesh) == 0u)) && (_e2584 > 0.01f)) && ((_e2588 & kFlagNoSlot0_) == 0u)) {
                                                    {
                                                        let _e2593 = v_uv0_1;
                                                        duv_1 = (_e2593 - vec2(0.5f));
                                                        let _e2598 = base;
                                                        acc = _e2598;
                                                        let _e2600 = wblur;
                                                        span = (_e2600 * 0.52f);
                                                        loop {
                                                            let _e2607 = k_1;
                                                            if !((_e2607 <= 3i)) {
                                                                break;
                                                            }
                                                            {
                                                                let _e2614 = k_1;
                                                                if (_e2614 == 0i) {
                                                                    continue;
                                                                }
                                                                let _e2617 = k_1;
                                                                let _e2619 = span;
                                                                a_3 = (f32(_e2617) * (_e2619 / 3f));
                                                                let _e2624 = a_3;
                                                                ca = cos(_e2624);
                                                                let _e2627 = a_3;
                                                                sa = sin(_e2627);
                                                                let _e2632 = ca;
                                                                let _e2633 = duv_1;
                                                                let _e2636 = sa;
                                                                let _e2637 = duv_1;
                                                                let _e2641 = sa;
                                                                let _e2642 = duv_1;
                                                                let _e2645 = ca;
                                                                let _e2646 = duv_1;
                                                                ruv = (vec2(0.5f) + vec2<f32>(((_e2632 * _e2633.x) - (_e2636 * _e2637.y)), ((_e2641 * _e2642.x) + (_e2645 * _e2646.y))));
                                                                let _e2653 = ruv;
                                                                let _e2654 = textureSample(slot0_tex, slot0_smp, _e2653);
                                                                s0_1 = _e2654;
                                                                let _e2656 = is_brake_or_hub;
                                                                if _e2656 {
                                                                    {
                                                                        let _e2657 = acc;
                                                                        let _e2658 = rim_default;
                                                                        let _e2659 = s0_1;
                                                                        let _e2661 = s0_1;
                                                                        acc = (_e2657 + mix(_e2658, _e2659.xyz, vec3(_e2661.w)));
                                                                    }
                                                                } else {
                                                                    let _e2666 = is_rim_painted;
                                                                    if _e2666 {
                                                                        {
                                                                            let _e2667 = s0_1;
                                                                            sluma = clamp(((dot(_e2667.xyz, vec3<f32>(0.2126f, 0.7152f, 0.0722f)) * 1.45f) + 0.12f), 0.2f, 1.15f);
                                                                            let _e2682 = acc;
                                                                            let _e2683 = rim_paint;
                                                                            let _e2684 = sluma;
                                                                            let _e2686 = s0_1;
                                                                            let _e2688 = s0_1;
                                                                            acc = (_e2682 + mix((_e2683 * _e2684), _e2686.xyz, vec3(_e2688.w)));
                                                                        }
                                                                    } else {
                                                                        {
                                                                            let _e2693 = acc;
                                                                            let _e2694 = s0_1;
                                                                            let _e2696 = rim_xml_tint;
                                                                            acc = (_e2693 + (_e2694.xyz * _e2696));
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                            continuing {
                                                                let _e2611 = k_1;
                                                                k_1 = (_e2611 + 1i);
                                                            }
                                                        }
                                                        let _e2699 = base;
                                                        let _e2700 = acc;
                                                        let _e2704 = wblur;
                                                        base = mix(_e2699, (_e2700 / vec3(7f)), vec3((_e2704 * 0.92f)));
                                                        let _e2709 = base;
                                                        let _e2710 = base;
                                                        let _e2719 = wblur;
                                                        base = mix(_e2709, (vec3(dot(_e2710, vec3<f32>(0.3f, 0.59f, 0.11f))) * 1.08f), vec3((_e2719 * 0.22f)));
                                                    }
                                                }
                                            }
                                        }
                                        let _e2724 = submat;
                                        if (_e2724 == 1u) {
                                            {
                                                metal = 0.94f;
                                                gloss = 0.96f;
                                                reflectivity = 0.72f;
                                            }
                                        } else {
                                            let _e2730 = submat;
                                            if (_e2730 == 2u) {
                                                {
                                                    metal = 0.2f;
                                                    gloss = 0.28f;
                                                    reflectivity = 0.04f;
                                                }
                                            } else {
                                                let _e2736 = submat;
                                                let _e2739 = submat;
                                                if ((_e2736 == 3u) || (_e2739 == 13u)) {
                                                    {
                                                        metal = 0.65f;
                                                        gloss = 0.52f;
                                                        reflectivity = 0.24f;
                                                    }
                                                } else {
                                                    let _e2746 = submat;
                                                    if (_e2746 == 14u) {
                                                        {
                                                            metal = 0.35f;
                                                            gloss = 0.24f;
                                                            reflectivity = 0.06f;
                                                        }
                                                    } else {
                                                        let _e2752 = submat;
                                                        if (_e2752 == 4u) {
                                                            {
                                                                metal = 0.72f;
                                                                gloss = 0.7f;
                                                                reflectivity = 0.35f;
                                                            }
                                                        } else {
                                                            {
                                                                let _e2760 = wblur;
                                                                gloss = mix(0.8f, 0.9f, _e2760);
                                                                metal = 0.66f;
                                                                let _e2763 = kIsInstPass;
                                                                let _e2765 = frame;
                                                                let _e2771 = flags;
                                                                if ((!(_e2763) && (_e2765.rim_shader.w > 0.5f)) && ((_e2771 & kFlagInstanced) == 0u)) {
                                                                    let _e2777 = frame;
                                                                    let _e2781 = frame;
                                                                    local_107 = clamp(((0.42f * _e2777.rim_shader.y) * _e2781.rim_shader.z), 0.08f, 0.9f);
                                                                } else {
                                                                    local_107 = 0.42f;
                                                                }
                                                                let _e2790 = local_107;
                                                                reflectivity = _e2790;
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                } else {
                                    let _e2791 = kAllowOpaqueMats;
                                    let _e2792 = kIsGlassBlend;
                                    let _e2794 = klass;
                                    if ((_e2791 || _e2792) && (_e2794 == kChrome)) {
                                        {
                                            let _e2797 = draw;
                                            wblur_1 = clamp(_e2797.params.w, 0f, 1f);
                                            let _e2804 = kAllowOpaqueMats;
                                            let _e2805 = kIsGlassBlend;
                                            if (_e2804 || _e2805) {
                                                {
                                                    let _e2807 = kIsGlassBlend;
                                                    let _e2808 = flags;
                                                    let _e2813 = wblur_1;
                                                    if ((_e2807 && ((_e2808 & kFlagHasBlurMesh) != 0u)) && (_e2813 > 0.35f)) {
                                                        {
                                                            let _e2820 = wblur_1;
                                                            alpha_2 = clamp((1f - smoothstep(0.35f, 0.85f, _e2820)), 0f, 1f);
                                                            is_fading_spoke = true;
                                                        }
                                                    }
                                                    let _e2827 = kAllowOpaqueMats;
                                                    let _e2830 = kIsInstPass;
                                                    let _e2833 = flags;
                                                    let _e2838 = wblur_1;
                                                    let _e2842 = flags;
                                                    if (((((_e2827 && !(kMobileFast)) && !(_e2830)) && ((_e2833 & kFlagHasBlurMesh) == 0u)) && (_e2838 > 0.01f)) && ((_e2842 & kFlagNoSlot0_) == 0u)) {
                                                        {
                                                            let _e2847 = v_uv0_1;
                                                            duv_2 = (_e2847 - vec2(0.5f));
                                                            let _e2852 = t0_;
                                                            acc_1 = _e2852.xyz;
                                                            let _e2855 = wblur_1;
                                                            span_1 = (_e2855 * 0.52f);
                                                            loop {
                                                                let _e2862 = k_2;
                                                                if !((_e2862 <= 3i)) {
                                                                    break;
                                                                }
                                                                {
                                                                    let _e2869 = k_2;
                                                                    if (_e2869 == 0i) {
                                                                        continue;
                                                                    }
                                                                    let _e2872 = k_2;
                                                                    let _e2874 = span_1;
                                                                    a_4 = (f32(_e2872) * (_e2874 / 3f));
                                                                    let _e2879 = a_4;
                                                                    ca_1 = cos(_e2879);
                                                                    let _e2882 = a_4;
                                                                    sa_1 = sin(_e2882);
                                                                    let _e2887 = ca_1;
                                                                    let _e2888 = duv_2;
                                                                    let _e2891 = sa_1;
                                                                    let _e2892 = duv_2;
                                                                    let _e2896 = sa_1;
                                                                    let _e2897 = duv_2;
                                                                    let _e2900 = ca_1;
                                                                    let _e2901 = duv_2;
                                                                    ruv_1 = (vec2(0.5f) + vec2<f32>(((_e2887 * _e2888.x) - (_e2891 * _e2892.y)), ((_e2896 * _e2897.x) + (_e2900 * _e2901.y))));
                                                                    let _e2908 = acc_1;
                                                                    let _e2909 = ruv_1;
                                                                    let _e2910 = textureSample(slot0_tex, slot0_smp, _e2909);
                                                                    acc_1 = (_e2908 + _e2910.xyz);
                                                                }
                                                                continuing {
                                                                    let _e2866 = k_2;
                                                                    k_2 = (_e2866 + 1i);
                                                                }
                                                            }
                                                            let _e2913 = base;
                                                            let _e2914 = acc_1;
                                                            let _e2918 = wblur_1;
                                                            base = mix(_e2913, (_e2914 / vec3(7f)), vec3((_e2918 * 0.88f)));
                                                        }
                                                    }
                                                }
                                            }
                                            let _e2923 = submat;
                                            if (_e2923 == 24u) {
                                                {
                                                    let _e2926 = flags;
                                                    if ((_e2926 & kFlagSlot1_) != 0u) {
                                                        let _e2930 = t1_;
                                                        local_108 = (_e2930.xyz * 0.55f);
                                                    } else {
                                                        local_108 = vec3<f32>(0.32f, 0.33f, 0.35f);
                                                    }
                                                    let _e2939 = local_108;
                                                    base = _e2939;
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
                                        let _e2946 = kAllowOpaqueMats;
                                        let _e2947 = klass;
                                        if (_e2946 && (_e2947 == kWorld)) {
                                            {
                                                let _e2950 = draw_tint;
                                                base = _e2950.xyz;
                                                reflectivity = 0.02f;
                                                gloss = 0.05f;
                                            }
                                        } else {
                                            let _e2954 = kAllowOpaqueMats;
                                            let _e2955 = klass;
                                            if (_e2954 && (_e2955 == kCarbon)) {
                                                {
                                                    let _e2958 = flags;
                                                    if ((_e2958 & kFlagSlot1_) != 0u) {
                                                        let _e2962 = t1_;
                                                        local_109 = _e2962.w;
                                                    } else {
                                                        local_109 = 0.5f;
                                                    }
                                                    let _e2966 = local_109;
                                                    cf_weave = _e2966;
                                                    let _e2972 = cf_weave;
                                                    base = mix(vec3(0.015f), vec3(0.055f), vec3(_e2972));
                                                    is_clearcoat = true;
                                                    coat_uses_smooth_normal = true;
                                                    let _e2977 = submat;
                                                    if (_e2977 == 25u) {
                                                        local_110 = 0.05f;
                                                    } else {
                                                        local_110 = 0.12f;
                                                    }
                                                    let _e2983 = local_110;
                                                    paint_metallic = _e2983;
                                                    paint_scale = 1f;
                                                    let _e2985 = submat;
                                                    if (_e2985 == 25u) {
                                                        local_111 = 0.03f;
                                                    } else {
                                                        local_111 = 0.06f;
                                                    }
                                                    let _e2991 = local_111;
                                                    reflectivity = _e2991;
                                                    let _e2992 = submat;
                                                    if (_e2992 == 25u) {
                                                        local_112 = 0.65f;
                                                    } else {
                                                        local_112 = 0.9f;
                                                    }
                                                    let _e2998 = local_112;
                                                    gloss = _e2998;
                                                }
                                            } else {
                                                let _e2999 = kAllowOpaqueMats;
                                                let _e3000 = klass;
                                                if (_e2999 && (_e3000 == kOpaque)) {
                                                    {
                                                        let _e3003 = flags;
                                                        if ((_e3003 & kFlagGrille) != 0u) {
                                                            {
                                                                gloss = 0.25f;
                                                                reflectivity = 0.04f;
                                                            }
                                                        } else {
                                                            let _e3009 = flags;
                                                            if ((_e3009 & kFlagFlat) != 0u) {
                                                                {
                                                                    gloss = 0.15f;
                                                                    reflectivity = 0.03f;
                                                                }
                                                            } else {
                                                                let _e3015 = submat;
                                                                if (_e3015 == 26u) {
                                                                    {
                                                                        let _e3018 = flags;
                                                                        if ((_e3018 & kFlagNoSlot0_) == 0u) {
                                                                            let _e3022 = t0_;
                                                                            local_113 = _e3022.xyz;
                                                                        } else {
                                                                            local_113 = vec3(0.75f);
                                                                        }
                                                                        let _e3027 = local_113;
                                                                        base = _e3027;
                                                                        metal = 0.82f;
                                                                        gloss = 0.9f;
                                                                        reflectivity = 0.65f;
                                                                        diffuse_scale = 0.3f;
                                                                    }
                                                                } else {
                                                                    let _e3032 = submat;
                                                                    if (_e3032 == 27u) {
                                                                        {
                                                                            let _e3035 = flags;
                                                                            if ((_e3035 & kFlagNoSlot0_) == 0u) {
                                                                                let _e3039 = t0_;
                                                                                local_114 = _e3039.xyz;
                                                                            } else {
                                                                                local_114 = vec3(0.4f);
                                                                            }
                                                                            let _e3044 = local_114;
                                                                            base = (_e3044 * 0.3f);
                                                                            metal = 0.45f;
                                                                            gloss = 0.5f;
                                                                            reflectivity = 0.12f;
                                                                        }
                                                                    } else {
                                                                        let _e3050 = submat;
                                                                        if (_e3050 == 28u) {
                                                                            {
                                                                                let _e3053 = flags;
                                                                                if ((_e3053 & kFlagNoSlot0_) != 0u) {
                                                                                    base = vec3<f32>(0.045f, 0.047f, 0.05f);
                                                                                } else {
                                                                                    let _e3063 = t0_;
                                                                                    let _e3065 = t0_;
                                                                                    let _e3069 = draw;
                                                                                    base = (mix(vec3(0f), _e3063.xyz, vec3(_e3065.w)) * _e3069.tint.xyz);
                                                                                }
                                                                                gloss = 0.18f;
                                                                                reflectivity = 0.03f;
                                                                            }
                                                                        } else {
                                                                            let _e3075 = submat;
                                                                            if (_e3075 == 29u) {
                                                                                {
                                                                                    let _e3078 = flags;
                                                                                    if ((_e3078 & kFlagNoSlot0_) == 0u) {
                                                                                        let _e3084 = t0_;
                                                                                        local_115 = mix(vec3(0.45f), clamp(_e3084.xyz, vec3(0f), vec3(1f)), vec3(0.55f));
                                                                                    } else {
                                                                                        local_115 = vec3(1f);
                                                                                    }
                                                                                    let _e3097 = local_115;
                                                                                    ao_r = _e3097;
                                                                                    let _e3103 = ao_r;
                                                                                    base = (vec3<f32>(0.55f, 0.02f, 0.02f) * _e3103);
                                                                                    gloss = 0.62f;
                                                                                    reflectivity = 0.045f;
                                                                                }
                                                                            } else {
                                                                                let _e3107 = submat;
                                                                                if (_e3107 == 18u) {
                                                                                    {
                                                                                        let _e3110 = flags;
                                                                                        if ((_e3110 & kFlagNoSlot0_) == 0u) {
                                                                                            let _e3116 = t0_;
                                                                                            local_116 = mix(vec3(0.35f), clamp(_e3116.xyz, vec3(0f), vec3(1f)), vec3(0.65f));
                                                                                        } else {
                                                                                            local_116 = vec3(1f);
                                                                                        }
                                                                                        let _e3129 = local_116;
                                                                                        ao = _e3129;
                                                                                        let _e3131 = flags;
                                                                                        if ((_e3131 & kFlagSlot1_) != 0u) {
                                                                                            let _e3139 = t1_;
                                                                                            local_117 = mix(vec3<f32>(0.028f, 0.03f, 0.033f), (_e3139.xyz * 0.35f), vec3(0.7f));
                                                                                        } else {
                                                                                            local_117 = vec3<f32>(0.028f, 0.03f, 0.033f);
                                                                                        }
                                                                                        let _e3151 = local_117;
                                                                                        uc = _e3151;
                                                                                        let _e3153 = uc;
                                                                                        let _e3154 = ao;
                                                                                        base = (_e3153 * _e3154);
                                                                                        gloss = 0.1f;
                                                                                        reflectivity = 0.02f;
                                                                                    }
                                                                                } else {
                                                                                    let _e3158 = flags;
                                                                                    if ((_e3158 & kFlagNoSlot0_) != 0u) {
                                                                                        {
                                                                                            base = vec3<f32>(0.04f, 0.042f, 0.046f);
                                                                                            gloss = 0.15f;
                                                                                            reflectivity = 0.025f;
                                                                                        }
                                                                                    } else {
                                                                                        let _e3168 = t0_;
                                                                                        let _e3172 = n_geom;
                                                                                        if ((_e3168.w < 0.1f) && (_e3172.y < -0.45f)) {
                                                                                            {
                                                                                                let _e3184 = t0_;
                                                                                                base = (vec3<f32>(0.03f, 0.032f, 0.035f) * mix(vec3(0.4f), clamp(_e3184.xyz, vec3(0f), vec3(1f)), vec3(0.6f)));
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
            let _e3197 = kAllowOpaqueMats;
            let _e3200 = kIsInstPass;
            let _e3204 = klass;
            let _e3206 = klass;
            let _e3209 = klass;
            let _e3212 = klass;
            let _e3215 = klass;
            let _e3217 = flags;
            if (((_e3197 && !(kCarClean)) && !((kMobileFast && _e3200))) && (((((_e3204 == kPaint) || (_e3206 == kOpaque)) || (_e3209 == kCarbon)) || (_e3212 == kRim)) || ((_e3215 == kLamp) && ((_e3217 & kFlagDamageMap) != 0u)))) {
                {
                    let _e3224 = kIsInstPass;
                    let _e3225 = flags;
                    inst_dd = (_e3224 || ((_e3225 & kFlagInstanced) != 0u));
                    let _e3231 = frame;
                    dmg_zones_v = _e3231.damage_zones;
                    let _e3234 = frame;
                    dmg_scratch_v = _e3234.damage_dirt.w;
                    let _e3238 = frame;
                    body_dirt_v = _e3238.damage_dirt.x;
                    let _e3242 = inst_dd;
                    if _e3242 {
                        {
                            let _e3243 = v_instance_1;
                            let _e3245 = global.car_instances[_e3243];
                            zbits = u32(round(max(_e3245.pad.y, 0f)));
                            let _e3253 = zbits;
                            let _e3257 = zbits;
                            let _e3263 = zbits;
                            let _e3269 = zbits;
                            dmg_zones_v = (vec4<f32>(f32((_e3253 & 63u)), f32(((_e3257 >> 6u) & 63u)), f32(((_e3263 >> 12u) & 63u)), f32(((_e3269 >> 18u) & 63u))) * 0.015873017f);
                            let _e3280 = v_instance_1;
                            let _e3282 = global.car_instances[_e3280];
                            dmg_scratch_v = clamp(_e3282.pad.z, 0f, 1f);
                            let _e3288 = v_instance_1;
                            let _e3290 = global.car_instances[_e3288];
                            dbits = u32(round(max(_e3290.pad.w, 0f)));
                            let _e3298 = dbits;
                            body_dirt_v = (f32((_e3298 & 255u)) * 0.003921569f);
                        }
                    }
                    let _e3308 = v_local_pos_1;
                    let _e3312 = dmg_zones_v;
                    z_front = (smoothstep(0.65f, 1.95f, -(_e3308.z)) * _e3312.x);
                    let _e3318 = v_local_pos_1;
                    let _e3321 = dmg_zones_v;
                    z_rear = (smoothstep(0.65f, 1.95f, _e3318.z) * _e3321.y);
                    let _e3327 = v_local_pos_1;
                    let _e3331 = dmg_zones_v;
                    x_left = (smoothstep(0.5f, 0.95f, -(_e3327.x)) * _e3331.z);
                    let _e3337 = v_local_pos_1;
                    let _e3340 = dmg_zones_v;
                    x_right = (smoothstep(0.5f, 0.95f, _e3337.x) * _e3340.w);
                    let _e3344 = z_front;
                    let _e3345 = z_rear;
                    let _e3347 = x_left;
                    let _e3348 = x_right;
                    local_dmg = clamp(max(max(_e3344, _e3345), max(_e3347, _e3348)), 0f, 1f);
                    let _e3355 = local_dmg;
                    let _e3358 = dmg_scratch_v;
                    if ((_e3355 > 0.02f) && (_e3358 > 0.01f)) {
                        {
                            let _e3362 = local_dmg;
                            let _e3363 = dmg_scratch_v;
                            dmg_amt = clamp((_e3362 * _e3363), 0f, 1f);
                            let _e3369 = kIsPlayerDrive;
                            let _e3371 = inst_dd;
                            if ((kMobileFast || _e3369) || _e3371) {
                                local_118 = 0.55f;
                            } else {
                                let _e3376 = v_local_pos_1;
                                let _e3380 = v_local_pos_1;
                                let _e3385 = v_local_pos_1;
                                let _e3390 = fbm(vec2<f32>(((_e3376.z * 7.5f) + (_e3380.x * 3f)), (_e3385.y * 22f)));
                                local_118 = smoothstep(0.48f, 0.84f, _e3390);
                            }
                            let _e3393 = local_118;
                            streak = _e3393;
                            let _e3402 = flags;
                            if ((_e3402 & kFlagDamageMap) != 0u) {
                                {
                                    let _e3406 = v_uv0_1;
                                    let _e3407 = textureSample(damage_map_tex, damage_map_smp, _e3406);
                                    dm = _e3407;
                                    let _e3409 = dm;
                                    let _e3411 = t0_;
                                    alpha_delta = clamp((_e3409.w - _e3411.w), 0f, 1f);
                                    let _e3420 = dm;
                                    let _e3422 = t0_;
                                    let _e3428 = t0_;
                                    let _e3430 = dm;
                                    opaque_delta = (smoothstep(0.08f, 0.35f, length((_e3420.xyz - _e3422.xyz))) * step(0.95f, min(_e3428.w, _e3430.w)));
                                    let _e3436 = alpha_delta;
                                    let _e3437 = opaque_delta;
                                    tex_dmg = max(_e3436, _e3437);
                                    let _e3440 = tex_dmg;
                                    let _e3443 = dmg_amt;
                                    let _e3448 = dmg_amt;
                                    scratch_mask = clamp(((_e3440 * smoothstep(0.02f, 0.55f, _e3443)) * (0.45f + (0.55f * _e3448))), 0f, 0.92f);
                                    let _e3455 = dm;
                                    dm_safe = min(_e3455.xyz, vec3(0.36f));
                                    let _e3471 = tex_dmg;
                                    bare_metal = mix(vec3<f32>(0.1f, 0.105f, 0.115f), vec3<f32>(0.28f, 0.3f, 0.33f), vec3(smoothstep(0.45f, 0.85f, _e3471)));
                                    let _e3476 = dm_safe;
                                    let _e3477 = bare_metal;
                                    let _e3480 = tex_dmg;
                                    dmg_col = mix(_e3476, _e3477, vec3((smoothstep(0.5f, 0.9f, _e3480) * 0.55f)));
                                }
                            } else {
                                {
                                    let _e3486 = v_uv0_1;
                                    let _e3489 = textureSample(shared_dirt_pattern_tex, shared_dirt_pattern_smp, (_e3486 * 4f));
                                    dp_4 = _e3489.xyz;
                                    let _e3492 = streak;
                                    let _e3493 = dmg_amt;
                                    scratch_mask = clamp(((_e3492 * _e3493) * 0.65f), 0f, 0.65f);
                                    let _e3504 = dp_4;
                                    dmg_col = mix(vec3<f32>(0.12f, 0.125f, 0.135f), min(_e3504, vec3(0.28f)), vec3(0.35f));
                                }
                            }
                            let _e3511 = base;
                            let _e3512 = dmg_col;
                            let _e3513 = scratch_mask;
                            base = mix(_e3511, _e3512, vec3(_e3513));
                            let _e3516 = gloss;
                            let _e3518 = scratch_mask;
                            gloss = mix(_e3516, 0.14f, (_e3518 * 0.85f));
                            let _e3522 = metal;
                            let _e3526 = scratch_mask;
                            metal = mix(_e3522, 0.45f, smoothstep(0.5f, 0.88f, _e3526));
                            let _e3529 = coat_mask;
                            let _e3531 = scratch_mask;
                            coat_mask = (_e3529 * (1f - (_e3531 * 0.92f)));
                        }
                    }
                    let _e3536 = body_dirt_v;
                    if (_e3536 > 0.01f) {
                        {
                            let _e3542 = v_local_pos_1;
                            low_mask = (1f - smoothstep(0.02f, 0.76f, _e3542.y));
                            let _e3547 = v_local_pos_1;
                            let _e3551 = v_local_pos_1;
                            let _e3555 = v_local_pos_1;
                            dirt_uv = ((_e3547.xz * 0.75f) + vec2<f32>((_e3551.y * 0.9f), (_e3555.y * 0.6f)));
                            let _e3562 = dirt_uv;
                            let _e3565 = textureSample(shared_dirt_pattern_tex, shared_dirt_pattern_smp, (_e3562 * 2.5f));
                            dpat = _e3565;
                            let _e3567 = inst_dd;
                            let _e3569 = frame;
                            has_car_dirt = (!(_e3567) && ((u32((max(_e3569.rim_tint_dirt.w, 0f) + 0.5f)) & 1u) != 0u));
                            let _e3587 = has_car_dirt;
                            let _e3588 = flags;
                            let _e3593 = klass;
                            let _e3596 = klass;
                            if (((_e3587 && ((_e3588 & kFlagNoSlot0_) == 0u)) && (_e3593 != kRim)) && (_e3596 != kCarbon)) {
                                {
                                    let _e3599 = v_uv0_1;
                                    let _e3600 = textureSample(shared_dirt_mask_tex, shared_dirt_mask_smp, _e3599);
                                    dmsk = _e3600;
                                    let _e3602 = dmsk;
                                    let _e3604 = dmsk;
                                    let _e3606 = dmsk;
                                    m_1 = clamp(max(_e3602.x, max(_e3604.y, _e3606.w)), 0.05f, 1f);
                                    let _e3613 = body_dirt_v;
                                    let _e3616 = low_mask;
                                    let _e3619 = m_1;
                                    dirt = clamp(((_e3613 * mix(0.45f, 1.05f, _e3616)) * _e3619), 0f, 0.9f);
                                }
                            } else {
                                {
                                    let _e3624 = dirt_uv;
                                    let _e3627 = textureSample(shared_dirt_mask_tex, shared_dirt_mask_smp, (_e3624 * 1.2f));
                                    dmsk_1 = _e3627;
                                    let _e3629 = dmsk_1;
                                    let _e3631 = dmsk_1;
                                    m_1 = clamp(max(_e3629.x, _e3631.w), 0.15f, 1f);
                                    let _e3637 = body_dirt_v;
                                    let _e3638 = low_mask;
                                    let _e3644 = m_1;
                                    dirt = clamp(((_e3637 * ((_e3638 * 0.85f) + 0.2f)) * _e3644), 0f, 0.88f);
                                }
                            }
                            let _e3653 = dpat;
                            mud_col = mix(vec3<f32>(0.18f, 0.12f, 0.075f), (_e3653.xyz * 0.45f), vec3(0.65f));
                            let _e3661 = base;
                            let _e3662 = mud_col;
                            let _e3663 = dirt;
                            base = mix(_e3661, _e3662, vec3(_e3663));
                            let _e3666 = gloss;
                            let _e3668 = dirt;
                            gloss = mix(_e3666, 0.08f, (_e3668 * 0.92f));
                            let _e3672 = metal;
                            let _e3674 = dirt;
                            metal = mix(_e3672, 0f, (_e3674 * 0.95f));
                            let _e3678 = coat_mask;
                            let _e3680 = dirt;
                            coat_mask = (_e3678 * (1f - (_e3680 * 0.95f)));
                        }
                    }
                }
            }
            let _e3687 = v_occlusion_1;
            occlusion = mix(0.35f, 1f, _e3687);
            let _e3690 = klass;
            let _e3692 = frame;
            ext_cabin = ((_e3690 == kInterior) && (_e3692.shadow_bias.y < 0.5f));
            let _e3699 = klass;
            let _e3701 = klass;
            let _e3704 = klass;
            let _e3706 = submat;
            if (((_e3699 == kInterior) || (_e3701 == kGauge)) || ((_e3704 == kChrome) && (_e3706 == 24u))) {
                {
                    let _e3711 = occlusion;
                    let _e3712 = ext_cabin;
                    if _e3712 {
                        local_119 = 0.44f;
                    } else {
                        local_119 = 0.72f;
                    }
                    let _e3716 = local_119;
                    occlusion = (_e3711 * _e3716);
                }
            }
            let _e3718 = frame;
            let _e3725 = safe_unit(_e3718.key_light.xyz, vec3<f32>(0f, 1f, 0f));
            key = _e3725;
            let _e3727 = view;
            let _e3728 = key;
            let _e3729 = safe_half_vec(_e3727, _e3728);
            h_6 = _e3729;
            let _e3731 = n_6;
            let _e3732 = h_6;
            nh_3 = clamp(dot(_e3731, _e3732), 0f, 1f);
            let _e3738 = n_6;
            let _e3739 = key;
            ndl = clamp(dot(_e3738, _e3739), 0f, 1f);
            let _e3745 = ext_cabin;
            if _e3745 {
                let _e3746 = ndl;
                ndl = (_e3746 * 0.16f);
            }
            let _e3765 = occlusion;
            occ_refl = _e3765;
            let _e3772 = frame;
            if (kDriveMode || (_e3772.drive.w > 0.5f)) {
                {
                    let _e3778 = frame;
                    let _e3781 = frame;
                    if (dot(_e3778.drive.xyz, _e3781.drive.xyz) > 0.000001f) {
                        let _e3787 = frame;
                        local_120 = normalize(_e3787.drive.xyz);
                    } else {
                        local_120 = vec3<f32>(0f, 1f, 0f);
                    }
                    let _e3796 = local_120;
                    up_3 = _e3796;
                    let _e3797 = frame;
                    if (_e3797.car_sun_color.w >= 0f) {
                        let _e3802 = frame;
                        local_122 = _e3802.car_sun_color.xyz;
                    } else {
                        let _e3805 = frame;
                        if (_e3805.sun_color.w >= 0f) {
                            let _e3810 = frame;
                            local_121 = (_e3810.sun_color.xyz * 0.48f);
                        } else {
                            local_121 = vec3<f32>(0.46536f, 0.401184f, 0.28032f);
                        }
                        let _e3826 = local_121;
                        local_122 = _e3826;
                    }
                    let _e3828 = local_122;
                    sun_col_1 = _e3828;
                    let _e3830 = frame;
                    if (_e3830.sun_color.w >= 0f) {
                        let _e3835 = frame;
                        local_123 = _e3835.car_light_top.xyz;
                    } else {
                        local_123 = kSkyColour;
                    }
                    let _e3839 = local_123;
                    sky_col = _e3839;
                    let _e3841 = frame;
                    if (_e3841.sun_color.w >= 0f) {
                        let _e3846 = frame;
                        local_124 = _e3846.car_light_bot.xyz;
                    } else {
                        local_124 = kGroundColour;
                    }
                    let _e3850 = local_124;
                    gnd_col_1 = _e3850;
                    let _e3852 = frame;
                    if (_e3852.track_light_color.w > 0.5f) {
                        let _e3857 = sun_col_1;
                        let _e3858 = frame;
                        sun_col_1 = (_e3857 * _e3858.track_light_color.xyz);
                    }
                    let _e3862 = frame;
                    if (_e3862.track_dark_color.w > 0.001f) {
                        {
                            let _e3867 = gnd_col_1;
                            let _e3868 = frame;
                            let _e3871 = frame;
                            gnd_col_1 = mix(_e3867, _e3868.track_dark_color.xyz, vec3(clamp(_e3871.track_dark_color.w, 0f, 1f)));
                        }
                    }
                    let _e3879 = frame;
                    if (_e3879.ground_color.w >= -0.5f) {
                        let _e3885 = frame;
                        local_125 = (_e3885.ground_color.xyz * 0.16f);
                    } else {
                        local_125 = vec3(0f);
                    }
                    let _e3893 = local_125;
                    world_gnd_bounce = _e3893;
                    let _e3895 = gnd_col_1;
                    let _e3896 = world_gnd_bounce;
                    let _e3897 = sky_col;
                    gnd_col_1 = max(_e3895, max(_e3896, min((_e3897 * 0.08f), vec3(0.018f))));
                    let _e3905 = frame;
                    if (_e3905.sun_color.w >= 0f) {
                        let _e3910 = frame;
                        local_126 = clamp(_e3910.sun_color.w, 0f, 1f);
                    } else {
                        let _e3916 = frame;
                        local_126 = clamp(_e3916.shadow.z, 0f, 1f);
                    }
                    let _e3923 = local_126;
                    shadow_scale = _e3923;
                    let _e3925 = kIsInstPass;
                    let _e3926 = kIsGlassBlend;
                    let _e3928 = flags;
                    fast_car_sh = (_e3925 || ((kMobileFast && _e3926) && ((_e3928 & kFlagInstanced) != 0u)));
                    let _e3935 = shadow_scale;
                    let _e3938 = ndl;
                    if ((_e3935 > 0.001f) && (_e3938 > 0f)) {
                        let _e3942 = v_position_1;
                        let _e3943 = n_geom;
                        let _e3944 = fast_car_sh;
                        let _e3945 = drive_shadow(_e3942, _e3943, _e3944);
                        local_127 = _e3945;
                    } else {
                        local_127 = 1f;
                    }
                    let _e3948 = local_127;
                    raw_lit = _e3948;
                    let _e3952 = ndl;
                    term_w = smoothstep(0.01f, 0.1f, _e3952);
                    let _e3957 = raw_lit;
                    let _e3958 = term_w;
                    let _e3960 = shadow_scale;
                    lit_2 = mix(1f, mix(1f, _e3957, _e3958), _e3960);
                    let _e3968 = n_6;
                    let _e3969 = key;
                    let _e3973 = shadow_scale;
                    sun_hemi = mix(1f, mix(0.56f, 1f, smoothstep(-0.25f, 0.25f, dot(_e3968, _e3969))), _e3973);
                    let _e3977 = n_6;
                    let _e3978 = up_3;
                    sh_u = clamp((0.5f + (0.5f * dot(_e3977, _e3978))), 0f, 1f);
                    if kMobileFast {
                        let _e3986 = sh_u;
                        let _e3987 = sh_u;
                        local_128 = (_e3986 * _e3987);
                    } else {
                        let _e3989 = sh_u;
                        local_128 = pow(_e3989, 1.85f);
                    }
                    let _e3993 = local_128;
                    sh_t = (_e3993 * 0.56f);
                    let _e3998 = lit_2;
                    let _e3999 = sun_hemi;
                    let _e4002 = shadow_scale;
                    let _e4004 = shadow_ambient_tint(((1f - (_e3998 * _e3999)) * _e4002));
                    sh_amb_tint = _e4004;
                    let _e4006 = frame;
                    if (_e4006.sun_color.w >= 0f) {
                        let _e4011 = frame;
                        local_129 = clamp(_e4011.car_light_top.w, 0.55f, 1.45f);
                    } else {
                        local_129 = 1f;
                    }
                    let _e4019 = local_129;
                    car_ibl_amb = _e4019;
                    let _e4021 = sun_col_1;
                    let _e4022 = ndl;
                    let _e4024 = lit_2;
                    let _e4028 = occlusion;
                    let _e4031 = gnd_col_1;
                    let _e4032 = sky_col;
                    let _e4033 = sh_t;
                    let _e4036 = occlusion;
                    let _e4038 = sh_amb_tint;
                    let _e4040 = sun_hemi;
                    let _e4042 = car_ibl_amb;
                    diffuse_light = ((((_e4021 * _e4022) * _e4024) * mix(0.6f, 1f, _e4028)) + ((((mix(_e4031, _e4032, vec3(_e4033)) * _e4036) * _e4038) * _e4040) * _e4042));
                    let _e4045 = kIsGlassBlend;
                    let _e4047 = flags;
                    skip_inst_glass_lights = ((kMobileFast && _e4045) && ((_e4047 & kFlagInstanced) != 0u));
                    if kMobileFast {
                        let _e4053 = kIsInstPass;
                        if _e4053 {
                            local_130 = 2i;
                        } else {
                            local_130 = 4i;
                        }
                        let _e4057 = local_130;
                        local_131 = _e4057;
                    } else {
                        local_131 = 24i;
                    }
                    let _e4060 = local_131;
                    hl_cap = _e4060;
                    let _e4062 = headlights;
                    let _e4068 = hl_cap;
                    hl_count = min(i32((_e4062.count_night.x + 0.5f)), _e4068);
                    let _e4071 = headlights;
                    hl_night = _e4071.count_night.y;
                    let _e4076 = skip_inst_glass_lights;
                    let _e4079 = hl_count;
                    let _e4083 = hl_night;
                    if kMobileFast {
                        local_132 = 0.02f;
                    } else {
                        local_132 = 0.004f;
                    }
                    let _e4087 = local_132;
                    let _e4091 = kIsInstPass;
                    let _e4094 = eye_dist;
                    if ((((!(kCarDayOnly) && !(_e4076)) && (_e4079 > 0i)) && (_e4083 > _e4087)) && ((!(kMobileFast) || !(_e4091)) || (_e4094 < 36f))) {
                        {
                            loop {
                                let _e4104 = i_3;
                                let _e4105 = hl_count;
                                if !((_e4104 < _e4105)) {
                                    break;
                                }
                                {
                                    let _e4111 = i_3;
                                    let _e4114 = headlights.beams[_e4111];
                                    origin = _e4114.origin_range.xyz;
                                    let _e4118 = i_3;
                                    let _e4121 = headlights.beams[_e4118];
                                    range = _e4121.origin_range.w;
                                    let _e4125 = v_position_1;
                                    let _e4126 = origin;
                                    to_p = (_e4125 - _e4126);
                                    let _e4129 = to_p;
                                    let _e4130 = to_p;
                                    d2_1 = dot(_e4129, _e4130);
                                    let _e4133 = d2_1;
                                    let _e4134 = range;
                                    let _e4135 = range;
                                    let _e4138 = d2_1;
                                    if ((_e4133 >= (_e4134 * _e4135)) || (_e4138 < 1.2f)) {
                                        continue;
                                    }
                                    let _e4142 = i_3;
                                    let _e4145 = headlights.beams[_e4142];
                                    bdir = _e4145.dir_power.xyz;
                                    let _e4149 = to_p;
                                    let _e4150 = bdir;
                                    if (dot(_e4149, _e4150) <= 0.35f) {
                                        continue;
                                    }
                                    let _e4154 = i_3;
                                    let _e4157 = headlights.beams[_e4154];
                                    let _e4159 = v_position_1;
                                    c_10 = (_e4157.proj * vec4<f32>(_e4159.x, _e4159.y, _e4159.z, 1f));
                                    let _e4167 = c_10;
                                    if (_e4167.w <= 0.1f) {
                                        continue;
                                    }
                                    let _e4171 = c_10;
                                    let _e4173 = c_10;
                                    buv = (((_e4171.xy / vec2(_e4173.w)) * 0.5f) + vec2(0.5f));
                                    let _e4183 = buv;
                                    let _e4187 = buv;
                                    let _e4192 = buv;
                                    let _e4197 = buv;
                                    if ((((_e4183.x <= 0f) || (_e4187.x >= 1f)) || (_e4192.y <= 0f)) || (_e4197.y >= 1f)) {
                                        continue;
                                    }
                                    let _e4202 = buv;
                                    let _e4203 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e4202);
                                    ck = _e4203;
                                    let _e4205 = ck;
                                    let _e4207 = ck;
                                    let _e4210 = ck;
                                    let _e4213 = ck;
                                    pattern = (max(max(_e4205.x, _e4207.y), _e4210.z) * max(_e4213.w, 0.25f));
                                    let _e4219 = d2_1;
                                    dist = sqrt(_e4219);
                                    let _e4223 = dist;
                                    let _e4224 = range;
                                    att = pow(clamp(f32((1f - (_e4223 / _e4224))), 0f, 1f), 1.45f);
                                    let _e4236 = buv;
                                    let _e4243 = buv;
                                    let _e4251 = buv;
                                    let _e4259 = buv;
                                    edge_1 = (((smoothstep(0f, 0.08f, f32(_e4236.x)) * (1f - smoothstep(0.92f, 1f, f32(_e4243.x)))) * smoothstep(0f, 0.08f, f32(_e4251.y))) * (1f - smoothstep(0.92f, 1f, f32(_e4259.y))));
                                    let _e4266 = n_6;
                                    let _e4267 = to_p;
                                    let _e4269 = dist;
                                    facing = max(dot(_e4266, vec3<f32>((-(_e4267) / vec3(_e4269)))), 0f);
                                    let _e4277 = hl_sum;
                                    let _e4278 = i_3;
                                    let _e4281 = headlights.beams[_e4278];
                                    let _e4284 = pattern;
                                    let _e4286 = att;
                                    let _e4288 = edge_1;
                                    let _e4290 = facing;
                                    let _e4292 = i_3;
                                    let _e4295 = headlights.beams[_e4292];
                                    hl_sum = (_e4277 + (((((_e4281.color.xyz * _e4284) * _e4286) * _e4288) * _e4290) * _e4295.dir_power.w));
                                }
                                continuing {
                                    let _e4108 = i_3;
                                    i_3 = (_e4108 + 1i);
                                }
                            }
                            let _e4300 = diffuse_light;
                            let _e4301 = hl_sum;
                            let _e4302 = hl_night;
                            diffuse_light = (_e4300 + ((_e4301 * _e4302) * 0.85f));
                        }
                    }
                    if kMobileFast {
                        local_133 = 2i;
                    } else {
                        local_133 = 6i;
                    }
                    let _e4310 = local_133;
                    dyn_cap = _e4310;
                    let _e4312 = frame;
                    let _e4319 = dyn_cap;
                    dyn_count = clamp(i32((_e4312.dyn_light_meta.x + 0.5f)), 0i, _e4319);
                    let _e4323 = skip_inst_glass_lights;
                    let _e4326 = dyn_count;
                    if ((!(kCarDayOnly) && !(_e4323)) && (_e4326 > 0i)) {
                        {
                            let _e4335 = gloss;
                            std_pow = mix(12f, 220f, _e4335);
                            let _e4338 = frame;
                            if (_e4338.ground_color.w >= -0.5f) {
                                local_134 = 1f;
                            } else {
                                local_134 = 0f;
                            }
                            let _e4347 = local_134;
                            let _e4350 = up_3;
                            let _e4351 = key;
                            let _e4356 = frame;
                            day_sun_k = ((_e4347 * smoothstep(0.06f, 0.3f, dot(_e4350, _e4351))) * (1f - clamp(_e4356.sky_color.w, 0f, 1f)));
                            loop {
                                let _e4367 = i_4;
                                let _e4368 = dyn_count;
                                if !((_e4367 < _e4368)) {
                                    break;
                                }
                                {
                                    let _e4374 = i_4;
                                    let _e4377 = frame.dyn_light_pos[_e4374];
                                    lpos = _e4377.xyz;
                                    let _e4380 = i_4;
                                    let _e4383 = frame.dyn_light_pos[_e4380];
                                    radius_1 = max(_e4383.w, 0.5f);
                                    let _e4388 = lpos;
                                    let _e4389 = v_position_1;
                                    to_l = (_e4388 - _e4389);
                                    let _e4392 = to_l;
                                    let _e4393 = to_l;
                                    d2_2 = dot(_e4392, _e4393);
                                    let _e4396 = radius_1;
                                    let _e4397 = radius_1;
                                    r2_ = (_e4396 * _e4397);
                                    let _e4400 = d2_2;
                                    let _e4401 = r2_;
                                    let _e4403 = d2_2;
                                    if ((_e4400 >= _e4401) || (_e4403 < 0.0001f)) {
                                        continue;
                                    }
                                    let _e4407 = d2_2;
                                    dist_1 = sqrt(_e4407);
                                    let _e4410 = to_l;
                                    let _e4411 = dist_1;
                                    L = vec3<f32>((_e4410 / vec3(_e4411)));
                                    let _e4416 = n_6;
                                    let _e4417 = L;
                                    ndl_l = max(dot(_e4416, _e4417), 0f);
                                    let _e4422 = ndl_l;
                                    if (_e4422 <= 0.001f) {
                                        continue;
                                    }
                                    let _e4425 = d2_2;
                                    let _e4426 = r2_;
                                    ratio = f32((_e4425 / _e4426));
                                    let _e4431 = ratio;
                                    let _e4432 = ratio;
                                    win = clamp((1f - (_e4431 * _e4432)), 0f, 1f);
                                    let _e4439 = win;
                                    let _e4440 = win;
                                    let _e4444 = d2_2;
                                    att_1 = ((_e4439 * _e4440) / f32((1f + (0.28f * _e4444))));
                                    let _e4450 = i_4;
                                    let _e4453 = frame.dyn_light_col[_e4450];
                                    raw_lc = _e4453.xyz;
                                    let _e4456 = raw_lc;
                                    let _e4458 = raw_lc;
                                    let _e4463 = raw_lc;
                                    let _e4465 = raw_lc;
                                    is_red_brake = ((_e4456.x > (_e4458.y * 4.5f)) && (_e4463.x > (_e4465.z * 6f)));
                                    let _e4472 = is_red_brake;
                                    if _e4472 {
                                        let _e4475 = day_sun_k;
                                        local_135 = mix(1f, 0.05f, _e4475);
                                    } else {
                                        let _e4479 = day_sun_k;
                                        local_135 = mix(1f, 0.65f, _e4479);
                                    }
                                    let _e4482 = local_135;
                                    dyn_day_atten = _e4482;
                                    let _e4484 = raw_lc;
                                    let _e4485 = att_1;
                                    let _e4486 = dyn_day_atten;
                                    lcol = (_e4484 * (_e4485 * _e4486));
                                    let _e4490 = i_4;
                                    let _e4493 = frame.dyn_light_col[_e4490];
                                    spec_s = max(_e4493.w, 0f);
                                    let _e4498 = dyn_diff;
                                    let _e4499 = lcol;
                                    let _e4500 = ndl_l;
                                    dyn_diff = (_e4498 + (_e4499 * _e4500));
                                    if !(kMobileFast) {
                                        {
                                            let _e4504 = L;
                                            let _e4505 = view;
                                            let _e4506 = safe_half_vec(_e4504, _e4505);
                                            H_l = _e4506;
                                            let _e4508 = n_6;
                                            let _e4509 = H_l;
                                            nh_l = clamp(dot(_e4508, _e4509), 0f, 1f);
                                            let _e4515 = dyn_spec_coat;
                                            let _e4516 = lcol;
                                            let _e4517 = nh_l;
                                            let _e4519 = ggx_d(_e4517, 0.09f);
                                            let _e4523 = ndl_l;
                                            let _e4525 = spec_s;
                                            dyn_spec_coat = (_e4515 + (((_e4516 * (_e4519 * 0.045f)) * _e4523) * _e4525));
                                            let _e4528 = dyn_spec_std;
                                            let _e4529 = lcol;
                                            let _e4530 = nh_l;
                                            let _e4531 = std_pow;
                                            let _e4532 = safe_spec_pow(_e4530, _e4531);
                                            let _e4535 = std_pow;
                                            let _e4541 = ndl_l;
                                            let _e4543 = gloss;
                                            let _e4545 = spec_s;
                                            dyn_spec_std = (_e4528 + (((((_e4529 * f32(_e4532)) * ((_e4535 + 8f) * 0.035f)) * _e4541) * _e4543) * _e4545));
                                        }
                                    }
                                }
                                continuing {
                                    let _e4371 = i_4;
                                    i_4 = (_e4371 + 1i);
                                }
                            }
                            let _e4548 = diffuse_light;
                            let _e4549 = dyn_diff;
                            diffuse_light = (_e4548 + _e4549);
                        }
                    }
                    let _e4551 = sun_col_1;
                    direct_col = _e4551;
                    let _e4552 = klass;
                    let _e4554 = submat;
                    if ((_e4552 == kChrome) && (_e4554 != 24u)) {
                        local_136 = 0.5f;
                    } else {
                        local_136 = 0.3f;
                    }
                    let _e4561 = local_136;
                    damp = _e4561;
                    let _e4563 = occlusion;
                    let _e4564 = damp;
                    let _e4566 = lit_2;
                    let _e4567 = sun_hemi;
                    occ_refl = (_e4563 * mix(_e4564, 1f, (_e4566 * _e4567)));
                }
            } else {
                {
                    let _e4571 = frame;
                    fill = normalize(_e4571.fill_light.xyz);
                    let _e4576 = n_6;
                    let _e4578 = env(_e4576, 6f);
                    let _e4579 = frame;
                    let _e4583 = occlusion;
                    let _e4585 = frame;
                    let _e4588 = ndl;
                    let _e4592 = occlusion;
                    let _e4595 = frame;
                    let _e4598 = n_6;
                    let _e4599 = fill;
                    let _e4604 = occlusion;
                    let _e4607 = frame;
                    diffuse_light = (((_e4578 * _e4579.tint_light.xyz) * _e4583) + ((((_e4585.key_light.w * _e4588) * mix(0.5f, 1f, _e4592)) + ((_e4595.fill_light.w * max(dot(_e4598, _e4599), 0f)) * _e4604)) * _e4607.tint_light.xyz));
                    let _e4612 = frame;
                    let _e4615 = frame;
                    direct_col = (_e4612.key_light.w * _e4615.tint_light.xyz);
                }
            }
            let _e4622 = flags;
            if ((kCarPassMode == 0i) && ((_e4622 & kFlagMirror) != 0u)) {
                {
                    let _e4627 = frame;
                    let _e4632 = draw;
                    let _e4638 = draw;
                    if (((_e4627.shadow_far_bias.w > 0.5f) && (_e4632.uv1_.y > 0f)) && (_e4638.uv1_.w > 0f)) {
                        {
                            let _e4648 = submat;
                            if (_e4648 == 10u) {
                                {
                                    u_lo = 0.004f;
                                    u_hi = 0.329f;
                                }
                            } else {
                                let _e4653 = submat;
                                if (_e4653 == 12u) {
                                    {
                                        u_lo = 0.671f;
                                        u_hi = 0.996f;
                                    }
                                }
                            }
                            let _e4658 = draw;
                            mir_mode = u32((max(_e4658.params.w, 0f) + 0.5f));
                            let _e4671 = mir_mode;
                            if ((_e4671 & 1u) != 0u) {
                                {
                                    let _e4676 = v_uv0_1;
                                    let _e4678 = draw;
                                    let _e4682 = draw;
                                    u_loc = clamp(((_e4676.x - _e4678.uv1_.x) * _e4682.uv1_.y), 0f, 1f);
                                    let _e4689 = mir_mode;
                                    if ((_e4689 & 2u) != 0u) {
                                        let _e4695 = u_loc;
                                        u_loc = (1f - _e4695);
                                    }
                                    let _e4697 = v_uv0_1;
                                    let _e4699 = draw;
                                    let _e4703 = draw;
                                    v_loc = clamp(((_e4697.y - _e4699.uv1_.z) * _e4703.uv1_.w), 0f, 1f);
                                    let _e4710 = mir_mode;
                                    if ((_e4710 & 4u) != 0u) {
                                        let _e4716 = v_loc;
                                        v_loc = (1f - _e4716);
                                    }
                                }
                            } else {
                                {
                                    let _e4718 = v_position_1;
                                    let _e4720 = draw;
                                    let _e4724 = draw;
                                    u_loc = clamp(((_e4718.x - _e4720.uv1_.x) * _e4724.uv1_.y), 0f, 1f);
                                    let _e4732 = v_position_1;
                                    let _e4734 = draw;
                                    let _e4738 = draw;
                                    v_loc = clamp((1f - ((_e4732.y - _e4734.uv1_.z) * _e4738.uv1_.w)), 0f, 1f);
                                }
                            }
                            let _e4746 = u_lo;
                            let _e4747 = u_hi;
                            let _e4749 = u_loc;
                            let _e4752 = v_loc;
                            muv_3 = vec2<f32>(mix(_e4746, _e4747, (1f - _e4749)), clamp(_e4752, 0.01f, 0.99f));
                            let _e4758 = muv_3;
                            let _e4759 = textureSample(mirror_map_tex, mirror_map_smp, _e4758);
                            colour_2 = (_e4759.xyz * 0.92f);
                        }
                    } else {
                        {
                            let _e4763 = r;
                            let _e4765 = env(_e4763, 0.25f);
                            colour_2 = (_e4765 * 0.85f);
                        }
                    }
                    alpha_2 = 1f;
                }
            } else {
                let _e4769 = kAllowOpaqueMats;
                let _e4770 = is_clearcoat;
                if (_e4769 && _e4770) {
                    {
                        let _e4772 = coat_uses_smooth_normal;
                        if _e4772 {
                            let _e4773 = n_smooth;
                            local_137 = _e4773;
                        } else {
                            let _e4774 = n_6;
                            local_137 = _e4774;
                        }
                        let _e4776 = local_137;
                        n_coat = _e4776;
                        let _e4780 = kIsInstPass;
                        let _e4783 = coat_uses_smooth_normal;
                        let _e4786 = frame;
                        let _e4792 = eye_dist;
                        let _e4796 = coat_mask;
                        if ((((((kEnableCarDetail && !(kEnvProbe)) && !(_e4780)) && !(_e4783)) && (_e4786.phase_b_params.x > 0.5f)) && (_e4792 < 4f)) && (_e4796 > 0.05f)) {
                            {
                                let _e4803 = eye_dist;
                                let _e4806 = coat_mask;
                                peel_fade = ((1f - smoothstep(1.8f, 4f, _e4803)) * _e4806);
                                let _e4809 = n_6;
                                an_p = abs(_e4809);
                                let _e4812 = an_p;
                                let _e4814 = an_p;
                                let _e4817 = an_p;
                                let _e4819 = an_p;
                                if ((_e4812.y >= _e4814.x) && (_e4817.y >= _e4819.z)) {
                                    let _e4823 = v_local_pos_1;
                                    local_139 = _e4823.xz;
                                } else {
                                    let _e4825 = an_p;
                                    let _e4827 = an_p;
                                    if (_e4825.x >= _e4827.z) {
                                        let _e4830 = v_local_pos_1;
                                        local_138 = _e4830.zy;
                                    } else {
                                        let _e4832 = v_local_pos_1;
                                        local_138 = _e4832.xy;
                                    }
                                    let _e4835 = local_138;
                                    local_139 = _e4835;
                                }
                                let _e4837 = local_139;
                                puv = _e4837;
                                let _e4839 = puv;
                                gp_1 = (_e4839 * 115f);
                                let _e4843 = gp_1;
                                let _e4844 = vnoise(_e4843);
                                p0_ = _e4844;
                                let _e4846 = gp_1;
                                let _e4851 = vnoise((_e4846 + vec2<f32>(0.35f, 0f)));
                                let _e4852 = p0_;
                                let _e4854 = gp_1;
                                let _e4859 = vnoise((_e4854 + vec2<f32>(0f, 0.35f)));
                                let _e4860 = p0_;
                                g_peel = vec2<f32>((_e4851 - _e4852), (_e4859 - _e4860));
                                let _e4864 = n_6;
                                let _e4865 = T_frame;
                                let _e4866 = g_peel;
                                let _e4869 = B_frame;
                                let _e4870 = g_peel;
                                let _e4875 = peel_fade;
                                n_coat = normalize((_e4864 + (((_e4865 * _e4866.x) + (_e4869 * _e4870.y)) * (0.045f * _e4875))));
                            }
                        }
                        let _e4880 = view;
                        let _e4882 = n_coat;
                        r_coat = reflect(-(_e4880), _e4882);
                        let _e4885 = n_coat;
                        let _e4886 = view;
                        nv_c = clamp(dot(_e4885, _e4886), 0f, 1f);
                        let _e4892 = n_coat;
                        let _e4893 = key;
                        nl_c = clamp(dot(_e4892, _e4893), 0f, 1f);
                        let _e4899 = n_coat;
                        let _e4900 = h_6;
                        nh_c = clamp(dot(_e4899, _e4900), 0f, 1f);
                        let _e4906 = kIsInstPass;
                        let _e4907 = flags;
                        is_inst = (_e4906 || ((_e4907 & kFlagInstanced) != 0u));
                        let _e4919 = klass;
                        if (_e4919 == kCarbon) {
                            {
                                p_fidx = 1.95f;
                                let _e4922 = submat;
                                if (_e4922 == 25u) {
                                    local_140 = 0.25f;
                                } else {
                                    local_140 = 0.85f;
                                }
                                let _e4928 = local_140;
                                p_fscl = _e4928;
                                p_cube = 1f;
                            }
                        } else {
                            let _e4930 = is_inst;
                            if !(_e4930) {
                                {
                                    let _e4932 = frame;
                                    p_fidx = clamp(_e4932.paint_shader_a.x, 1f, 5f);
                                    let _e4938 = frame;
                                    p_fscl = clamp(_e4938.paint_shader_a.y, 0f, 1.5f);
                                    let _e4944 = frame;
                                    p_cube = clamp(_e4944.paint_shader_a.z, 0f, 2f);
                                }
                            }
                        }
                        let _e4950 = klass;
                        let _e4952 = p_fidx;
                        let _e4955 = p_fscl;
                        is_factory_matte = ((_e4950 != kCarbon) && ((_e4952 <= 1.25f) && (_e4955 <= 0.3f)));
                        let _e4960 = p_fidx;
                        let _e4963 = p_fidx;
                        f0_ratio = ((_e4960 - 1f) / (_e4963 + 1f));
                        let _e4968 = f0_ratio;
                        let _e4969 = f0_ratio;
                        let _e4971 = is_factory_matte;
                        if _e4971 {
                            local_141 = 0.004f;
                        } else {
                            local_141 = 0.038f;
                        }
                        let _e4975 = local_141;
                        F0_coat = clamp((_e4968 * _e4969), _e4975, 0.35f);
                        let _e4980 = nv_c;
                        omv_c = (1f - _e4980);
                        let _e4983 = omv_c;
                        let _e4984 = omv_c;
                        omv_c2_ = (_e4983 * _e4984);
                        let _e4988 = nl_c;
                        oml_c = (1f - _e4988);
                        let _e4991 = oml_c;
                        let _e4992 = oml_c;
                        oml_c2_ = (_e4991 * _e4992);
                        let _e4996 = is_factory_matte;
                        let _e4999 = frame;
                        if ((!(kMobileFast) && !(_e4996)) && (kDriveMode || (_e4999.drive.w > 0.5f))) {
                            let _e5006 = omv_c;
                            local_142 = pow(max(_e5006, 0f), 4.5f);
                        } else {
                            let _e5011 = omv_c2_;
                            let _e5012 = omv_c2_;
                            let _e5014 = omv_c;
                            local_142 = ((_e5011 * _e5012) * _e5014);
                        }
                        let _e5017 = local_142;
                        coat_fres_v = _e5017;
                        let _e5019 = F0_coat;
                        let _e5021 = F0_coat;
                        let _e5023 = p_fscl;
                        let _e5025 = coat_fres_v;
                        let _e5028 = F0_coat;
                        let _e5031 = coat_mask;
                        F_coat_v = (clamp((_e5019 + (((1f - _e5021) * _e5023) * _e5025)), _e5028, 0.9f) * _e5031);
                        let _e5034 = F0_coat;
                        let _e5036 = F0_coat;
                        let _e5038 = p_fscl;
                        let _e5040 = oml_c2_;
                        let _e5041 = oml_c2_;
                        let _e5043 = oml_c;
                        let _e5047 = F0_coat;
                        let _e5050 = coat_mask;
                        F_coat_l = (clamp((_e5034 + (((1f - _e5036) * _e5038) * ((_e5040 * _e5041) * _e5043))), _e5047, 0.9f) * _e5050);
                        let _e5055 = n_coat;
                        let _e5056 = up_3;
                        up_coat = smoothstep(0f, 0.6f, dot(_e5055, _e5056));
                        let _e5060 = klass;
                        let _e5062 = is_factory_matte;
                        if ((_e5060 == kPaint) && !(_e5062)) {
                            let _e5065 = frame;
                            local_143 = clamp(_e5065.mat_car_scales.x, 0.4f, 1.8f);
                        } else {
                            local_143 = 1f;
                        }
                        let _e5073 = local_143;
                        mat_cc_scale = _e5073;
                        let _e5075 = frame;
                        if (kDriveMode || (_e5075.drive.w > 0.5f)) {
                            let _e5083 = up_coat;
                            local_144 = mix(0.38f, 1.32f, _e5083);
                        } else {
                            local_144 = 0.72f;
                        }
                        let _e5087 = local_144;
                        let _e5088 = is_factory_matte;
                        if _e5088 {
                            let _e5091 = p_fscl;
                            local_145 = mix(0.18f, 0.65f, clamp((_e5091 / 0.3f), 0f, 1f));
                        } else {
                            local_145 = 1f;
                        }
                        let _e5100 = local_145;
                        let _e5102 = mat_cc_scale;
                        coat_env_scale = ((_e5087 * _e5100) * _e5102);
                        let _e5105 = is_factory_matte;
                        if _e5105 {
                            local_147 = 3.8f;
                        } else {
                            let _e5107 = klass;
                            let _e5109 = submat;
                            if ((_e5107 == kCarbon) && (_e5109 == 25u)) {
                                local_146 = 2.2f;
                            } else {
                                local_146 = 0.2f;
                            }
                            let _e5116 = local_146;
                            local_147 = _e5116;
                        }
                        let _e5118 = local_147;
                        coat_env_lod = _e5118;
                        let _e5120 = is_inst;
                        let _e5122 = eye_dist;
                        if ((kMobileFast && _e5120) && (_e5122 > 75f)) {
                            let _e5126 = frame;
                            let _e5129 = frame;
                            let _e5134 = up_coat;
                            let _e5139 = occ_refl;
                            let _e5141 = coat_env_scale;
                            local_148 = ((mix(_e5126.ground_color.xyz, _e5129.sky_color.xyz, vec3((0.35f + (0.65f * _e5134)))) * _e5139) * _e5141);
                        } else {
                            let _e5143 = r_coat;
                            let _e5144 = coat_env_lod;
                            let _e5145 = env(_e5143, _e5144);
                            let _e5146 = frame;
                            let _e5150 = occ_refl;
                            let _e5152 = coat_env_scale;
                            local_148 = (((_e5145 * _e5146.reflect_tint.xyz) * _e5150) * _e5152);
                        }
                        let _e5155 = local_148;
                        coat_refl = _e5155;
                        let _e5157 = is_factory_matte;
                        if _e5157 {
                            local_150 = 0.32f;
                        } else {
                            let _e5159 = klass;
                            let _e5161 = submat;
                            if ((_e5159 == kCarbon) && (_e5161 == 25u)) {
                                local_149 = 0.16f;
                            } else {
                                local_149 = 0.065f;
                            }
                            let _e5168 = local_149;
                            local_150 = _e5168;
                        }
                        let _e5170 = local_150;
                        coat_rough = _e5170;
                        let _e5172 = p_fscl;
                        let _e5173 = mat_cc_scale;
                        coat_spec_scale = clamp((_e5172 * _e5173), 0f, 1.5f);
                        let _e5179 = nh_c;
                        let _e5180 = coat_rough;
                        let _e5181 = ggx_d(_e5179, _e5180);
                        let _e5185 = coat_spec_scale;
                        coat_ggx = ((f32(_e5181) * 0.022f) * _e5185);
                        let _e5188 = is_inst;
                        let _e5190 = klass;
                        let _e5193 = frame;
                        if ((!(_e5188) && (_e5190 != kCarbon)) && (_e5193.paint_shader_a.w > 0.001f)) {
                            let _e5199 = nh_c;
                            let _e5200 = frame;
                            let _e5206 = safe_spec_pow(_e5199, clamp(_e5200.paint_shader_d.z, 8f, 256f));
                            let _e5208 = frame;
                            local_151 = ((f32(_e5206) * _e5208.paint_shader_a.w) * 0.35f);
                        } else {
                            local_151 = 0f;
                        }
                        let _e5216 = local_151;
                        xml_spec1_ = _e5216;
                        let _e5218 = direct_col;
                        let _e5219 = coat_ggx;
                        let _e5220 = xml_spec1_;
                        let _e5223 = nl_c;
                        let _e5225 = lit_2;
                        let _e5227 = dyn_spec_coat;
                        let _e5228 = coat_spec_scale;
                        let _e5231 = coat_mask;
                        coat_spec = (((((_e5218 * (_e5219 + _e5220)) * _e5223) * _e5225) + (_e5227 * _e5228)) * _e5231);
                        let _e5235 = F_coat_v;
                        let _e5238 = F_coat_l;
                        base_atten_direct = ((1f - _e5235) * (1f - _e5238));
                        let _e5243 = F_coat_v;
                        base_atten_ibl = (1f - _e5243);
                        let _e5248 = frame;
                        let _e5254 = klass;
                        if ((kDriveMode || (_e5248.drive.w > 0.5f)) && (_e5254 == kPaint)) {
                            {
                                let _e5261 = v_local_pos_1;
                                lower_ao = mix(0.62f, 1f, smoothstep(0.05f, 0.78f, _e5261.y));
                                let _e5268 = ndl;
                                let _e5269 = lit_2;
                                sun_face = mix(0.76f, 0.96f, clamp((_e5268 * _e5269), 0f, 1f));
                                let _e5276 = sun_face;
                                let _e5277 = lower_ao;
                                paint_drive_atten = (_e5276 * _e5277);
                            }
                        }
                        let _e5279 = base;
                        let _e5280 = paint_scale;
                        let _e5282 = paint_drive_atten;
                        let _e5284 = diffuse_light;
                        let _e5286 = base_atten_ibl;
                        basecoat = ((((_e5279 * _e5280) * _e5282) * _e5284) * _e5286);
                        let _e5289 = paint_metallic;
                        if (_e5289 > 0.01f) {
                            {
                                let _e5292 = coat_uses_smooth_normal;
                                if (kMobileFast && !(_e5292)) {
                                    let _e5295 = coat_refl;
                                    let _e5296 = p_cube;
                                    let _e5297 = coat_env_scale;
                                    local_152 = (_e5295 * (_e5296 / max(_e5297, 0.05f)));
                                } else {
                                    let _e5302 = r;
                                    let _e5304 = env(_e5302, 3.4f);
                                    let _e5305 = frame;
                                    let _e5309 = occ_refl;
                                    let _e5311 = p_cube;
                                    local_152 = (((_e5304 * _e5305.reflect_tint.xyz) * _e5309) * _e5311);
                                }
                                let _e5314 = local_152;
                                met_cube = _e5314;
                                let _e5316 = is_inst;
                                if _e5316 {
                                    local_153 = vec4<f32>(3f, 12f, 2f, 4f);
                                } else {
                                    let _e5322 = frame;
                                    local_153 = _e5322.paint_shader_b;
                                }
                                let _e5325 = local_153;
                                ps_b = _e5325;
                                let _e5327 = ps_b;
                                s2_gain = clamp((_e5327.x / 7f), 0.25f, 2.2f);
                                let _e5336 = ps_b;
                                s2_alpha = clamp((sqrt((2f / max((_e5336.y + 2f), 3f))) * 0.52f), 0.14f, 0.45f);
                                let _e5350 = nh_3;
                                let _e5351 = s2_alpha;
                                let _e5352 = ggx_d(_e5350, _e5351);
                                let _e5356 = s2_gain;
                                lobe_mid = ((f32(_e5352) * 0.15f) * _e5356);
                                let _e5361 = is_inst;
                                if !((kMobileFast && _e5361)) {
                                    {
                                        let _e5364 = ps_b;
                                        s3_gain = clamp((_e5364.z / 6f), 0.25f, 2.2f);
                                        let _e5373 = ps_b;
                                        s3_alpha = clamp((sqrt((2f / max((_e5373.w + 2f), 3f))) * 0.82f), 0.28f, 0.72f);
                                        let _e5387 = nh_3;
                                        let _e5388 = s3_alpha;
                                        let _e5389 = ggx_d(_e5387, _e5388);
                                        let _e5393 = s3_gain;
                                        lobe_broad = ((f32(_e5389) * 0.24f) * _e5393);
                                    }
                                }
                                let _e5395 = base;
                                flake_tint = mix(_e5395, vec3(0.95f), vec3(0.35f));
                                let _e5402 = basecoat;
                                let _e5403 = base;
                                let _e5404 = met_cube;
                                let _e5407 = paint_drive_atten;
                                let _e5410 = paint_metallic;
                                let _e5412 = base_atten_ibl;
                                basecoat = (_e5402 + ((((_e5403 * _e5404) * (0.36f * _e5407)) * _e5410) * _e5412));
                                let _e5415 = basecoat;
                                let _e5416 = base;
                                let _e5417 = direct_col;
                                let _e5419 = lobe_mid;
                                let _e5420 = lobe_broad;
                                let _e5423 = ndl;
                                let _e5425 = lit_2;
                                let _e5427 = paint_metallic;
                                let _e5429 = base_atten_direct;
                                basecoat = (_e5415 + ((((((_e5416 * _e5417) * (_e5419 + _e5420)) * _e5423) * _e5425) * _e5427) * _e5429));
                                let _e5436 = is_inst;
                                let _e5439 = flake_boost;
                                if ((((kEnableCarDetail && !(kEnvProbe)) && !(kMobileFast)) && !(_e5436)) && (_e5439 > 0.01f)) {
                                    {
                                        let _e5443 = v_local_pos_1;
                                        let _e5444 = n_6;
                                        let _e5445 = h_6;
                                        let _e5446 = T_frame;
                                        let _e5447 = B_frame;
                                        let _e5449 = frame;
                                        let _e5452 = eval_multiscale_flake(_e5443, _e5444, _e5445, _e5446, _e5447, 220f, _e5449.phase_b_params.x);
                                        glint = _e5452;
                                        let _e5454 = basecoat;
                                        let _e5455 = flake_tint;
                                        let _e5456 = direct_col;
                                        let _e5458 = glint;
                                        let _e5460 = flake_boost;
                                        let _e5461 = frame;
                                        let _e5469 = ndl;
                                        let _e5471 = lit_2;
                                        let _e5473 = paint_metallic;
                                        let _e5475 = base_atten_direct;
                                        basecoat = (_e5454 + (((((((_e5455 * _e5456) * _e5458) * (_e5460 * clamp(_e5461.mat_car_scales.y, 0f, 2.5f))) * _e5469) * _e5471) * _e5473) * _e5475));
                                    }
                                }
                            }
                        }
                        let _e5478 = basecoat;
                        let _e5479 = F_coat_v;
                        let _e5480 = coat_refl;
                        let _e5483 = coat_spec;
                        let _e5485 = emissive;
                        colour_2 = (((_e5478 + (_e5479 * _e5480)) + _e5483) + _e5485);
                    }
                } else {
                    let _e5487 = kAllowOpaqueMats;
                    let _e5488 = kIsInstPass;
                    let _e5492 = klass;
                    let _e5495 = submat;
                    let _e5498 = submat;
                    if (((_e5487 && !((kMobileFast && _e5488))) && (_e5492 == kRim)) && ((_e5495 == 3u) || (_e5498 == 13u))) {
                        {
                            let _e5503 = v_hub_radial_1;
                            let _e5504 = n_6;
                            let _e5505 = v_hub_radial_1;
                            let _e5506 = n_6;
                            rad_v = (_e5503 - (_e5504 * dot(_e5505, _e5506)));
                            let _e5511 = rad_v;
                            rlen = length(_e5511);
                            let _e5514 = rlen;
                            if (_e5514 > 0.0001f) {
                                let _e5517 = rad_v;
                                let _e5518 = rlen;
                                local_154 = (_e5517 / vec3(_e5518));
                            } else {
                                let _e5521 = T_frame;
                                local_154 = _e5521;
                            }
                            let _e5523 = local_154;
                            R_axis = _e5523;
                            let _e5525 = n_6;
                            let _e5526 = R_axis;
                            T_axis = normalize(cross(_e5525, _e5526));
                            let _e5530 = n_6;
                            let _e5531 = h_6;
                            let _e5532 = T_axis;
                            let _e5533 = R_axis;
                            let _e5536 = aniso_ggx_d(_e5530, _e5531, _e5532, _e5533, 0.09f, 0.45f);
                            d_aniso = _e5536;
                            let _e5540 = base;
                            let _e5543 = metal;
                            rotor_f0_ = mix(vec3(0.04f), (_e5540 * 1.15f), vec3(_e5543));
                            let _e5548 = nv;
                            omv_rot = (1f - _e5548);
                            let _e5551 = omv_rot;
                            let _e5552 = omv_rot;
                            omv_rot2_ = (_e5551 * _e5552);
                            let _e5555 = rotor_f0_;
                            let _e5558 = rotor_f0_;
                            let _e5560 = omv_rot2_;
                            let _e5561 = omv_rot2_;
                            let _e5563 = omv_rot;
                            rotor_f = (_e5555 + ((vec3(1f) - _e5558) * ((_e5560 * _e5561) * _e5563)));
                            let _e5568 = direct_col;
                            let _e5569 = rotor_f;
                            let _e5571 = d_aniso;
                            let _e5575 = ndl;
                            let _e5577 = lit_2;
                            let _e5579 = dyn_spec_std;
                            aniso_spec = (((((_e5568 * _e5569) * (_e5571 * 0.18f)) * _e5575) * _e5577) + (_e5579 * 0.45f));
                            let _e5587 = kIsInstPass;
                            if !(_e5587) {
                                {
                                    let _e5591 = flags;
                                    if ((_e5591 & kFlagInstanced) == 0u) {
                                        {
                                            let _e5595 = v_local_pos_1;
                                            disc_r = length(_e5595.yz);
                                            let _e5599 = draw;
                                            let _e5604 = draw;
                                            if ((_e5599.params.w >= 0.08f) && (_e5604.params.w <= 0.3f)) {
                                                let _e5610 = draw;
                                                local_155 = _e5610.params.w;
                                            } else {
                                                local_155 = 0.175f;
                                            }
                                            let _e5615 = local_155;
                                            rotor_r = _e5615;
                                            let _e5617 = rotor_r;
                                            let _e5620 = rotor_r;
                                            let _e5623 = disc_r;
                                            let _e5626 = rotor_r;
                                            let _e5629 = rotor_r;
                                            let _e5632 = disc_r;
                                            pad_ring = (smoothstep((_e5617 * 0.42f), (_e5620 * 0.64f), _e5623) * (1f - smoothstep((_e5626 * 0.94f), (_e5629 * 1.18f), _e5632)));
                                            let _e5637 = submat;
                                            let _e5640 = v_position_1;
                                            is_rear_rotor = ((_e5637 == 13u) || (_e5640.z > 0.15f));
                                            let _e5646 = frame;
                                            let _e5649 = frame;
                                            front_h = max(_e5646.dyn_light_meta.y, _e5649.phase_b_params.y);
                                            let _e5654 = frame;
                                            let _e5659 = frame;
                                            if ((_e5654.dyn_light_meta.y > 0.0001f) || (_e5659.dyn_light_meta.z > 0.0001f)) {
                                                let _e5665 = frame;
                                                local_156 = _e5665.dyn_light_meta.z;
                                            } else {
                                                let _e5668 = frame;
                                                local_156 = (_e5668.phase_b_params.y * 0.4286f);
                                            }
                                            let _e5674 = local_156;
                                            rear_h = _e5674;
                                            let _e5676 = is_rear_rotor;
                                            if _e5676 {
                                                let _e5677 = rear_h;
                                                local_157 = _e5677;
                                            } else {
                                                let _e5678 = front_h;
                                                local_157 = _e5678;
                                            }
                                            let _e5680 = local_157;
                                            rotor_heat = _e5680;
                                            let _e5681 = rotor_heat;
                                            let _e5682 = blackbody_rotor_rgb(_e5681);
                                            let _e5683 = pad_ring;
                                            let _e5685 = frame;
                                            thermal_glow = ((_e5682 * _e5683) * clamp(_e5685.track_road_rotor.w, 0f, 2.5f));
                                        }
                                    }
                                }
                            }
                            let _e5692 = r;
                            let _e5694 = gloss;
                            let _e5698 = env(_e5692, ((1f - _e5694) * 6f));
                            let _e5699 = frame;
                            let _e5703 = occ_refl;
                            reflection = ((_e5698 * _e5699.reflect_tint.xyz) * _e5703);
                            let _e5706 = base;
                            let _e5708 = metal;
                            let _e5711 = diffuse_light;
                            let _e5713 = rotor_f;
                            let _e5714 = reflection;
                            let _e5719 = aniso_spec;
                            let _e5721 = thermal_glow;
                            let _e5723 = emissive;
                            colour_2 = ((((((_e5706 * (1f - _e5708)) * _e5711) + ((_e5713 * _e5714) * 0.85f)) + _e5719) + _e5721) + _e5723);
                        }
                    } else {
                        {
                            let _e5726 = nv;
                            omv_std = (1f - _e5726);
                            let _e5729 = omv_std;
                            let _e5730 = omv_std;
                            omv_std2_ = (_e5729 * _e5730);
                            let _e5733 = reflectivity;
                            let _e5734 = gloss;
                            let _e5735 = reflectivity;
                            let _e5737 = reflectivity;
                            let _e5739 = omv_std2_;
                            let _e5740 = omv_std2_;
                            let _e5742 = omv_std;
                            fresnel = (_e5733 + ((max(_e5734, _e5735) - _e5737) * ((_e5739 * _e5740) * _e5742)));
                            let _e5747 = fresnel;
                            let _e5749 = base;
                            let _e5752 = fresnel;
                            let _e5755 = metal;
                            specular_colour = mix(vec3(_e5747), (_e5749 * mix(0.5f, 1f, _e5752)), vec3(_e5755));
                            let _e5761 = gloss;
                            let _e5762 = gloss;
                            env_gain = mix(0.12f, 1f, (_e5761 * _e5762));
                            let _e5766 = klass;
                            if (_e5766 == kInterior) {
                                {
                                    let _e5768 = submat;
                                    if (_e5768 == 23u) {
                                        local_160 = 0f;
                                    } else {
                                        let _e5772 = submat;
                                        if (_e5772 == 19u) {
                                            local_159 = 0.18f;
                                        } else {
                                            let _e5776 = submat;
                                            if (_e5776 == 5u) {
                                                local_158 = 0.1f;
                                            } else {
                                                local_158 = 0.02f;
                                            }
                                            let _e5782 = local_158;
                                            local_159 = _e5782;
                                        }
                                        let _e5784 = local_159;
                                        local_160 = _e5784;
                                    }
                                    let _e5786 = local_160;
                                    env_gain = _e5786;
                                }
                            } else {
                                let _e5787 = klass;
                                let _e5789 = submat;
                                if ((_e5787 == kChrome) && (_e5789 == 24u)) {
                                    {
                                        env_gain = 0.3f;
                                    }
                                } else {
                                    let _e5794 = is_matte_paint;
                                    let _e5795 = kIsInstPass;
                                    let _e5798 = flags;
                                    if ((_e5794 && !(_e5795)) && ((_e5798 & kFlagInstanced) == 0u)) {
                                        {
                                            let _e5803 = frame;
                                            env_gain = clamp((_e5803.paint_shader_a.z * 0.35f), 0.04f, 0.35f);
                                        }
                                    }
                                }
                            }
                            let _e5811 = env_gain;
                            if (_e5811 > 0.01f) {
                                let _e5814 = r;
                                let _e5816 = gloss;
                                let _e5820 = env(_e5814, ((1f - _e5816) * 6f));
                                let _e5821 = frame;
                                let _e5825 = occ_refl;
                                let _e5827 = env_gain;
                                local_161 = (((_e5820 * _e5821.reflect_tint.xyz) * _e5825) * _e5827);
                            } else {
                                local_161 = vec3(0f);
                            }
                            let _e5832 = local_161;
                            reflection_1 = _e5832;
                            let _e5836 = gloss;
                            spec_exp = mix(8f, 400f, _e5836);
                            let _e5839 = gloss;
                            spec_gain = _e5839;
                            let _e5841 = klass;
                            if (_e5841 == kInterior) {
                                {
                                    let _e5843 = submat;
                                    if (_e5843 == 23u) {
                                        {
                                            spec_gain = 0f;
                                        }
                                    } else {
                                        let _e5847 = submat;
                                        let _e5850 = submat;
                                        if ((_e5847 == 5u) || (_e5850 == 19u)) {
                                            {
                                                let _e5856 = gloss;
                                                spec_exp = mix(16f, 120f, _e5856);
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
                                let _e5860 = is_matte_paint;
                                let _e5861 = kIsInstPass;
                                let _e5864 = flags;
                                if ((_e5860 && !(_e5861)) && ((_e5864 & kFlagInstanced) == 0u)) {
                                    {
                                        let _e5869 = frame;
                                        spec_exp = clamp(_e5869.paint_shader_b.y, 4f, 64f);
                                        let _e5875 = frame;
                                        spec_gain = clamp((_e5875.paint_shader_b.x * 0.14f), 0.08f, 0.48f);
                                    }
                                }
                            }
                            let _e5883 = nh_3;
                            let _e5884 = spec_exp;
                            let _e5885 = safe_spec_pow(_e5883, _e5884);
                            spec_pow_v = f32(_e5885);
                            let _e5888 = frame;
                            if (kDriveMode || (_e5888.drive.w > 0.5f)) {
                                let _e5894 = direct_col;
                                let _e5895 = spec_pow_v;
                                let _e5897 = spec_exp;
                                let _e5905 = ndl;
                                let _e5907 = lit_2;
                                let _e5909 = spec_gain;
                                let _e5911 = dyn_spec_std;
                                let _e5912 = klass;
                                if (_e5912 == kInterior) {
                                    let _e5914 = spec_gain;
                                    local_162 = _e5914;
                                } else {
                                    local_162 = 1f;
                                }
                                let _e5917 = local_162;
                                local_163 = ((((((_e5894 * _e5895) * min(((_e5897 + 8f) * 0.04f), 12f)) * _e5905) * _e5907) * _e5909) + (_e5911 * _e5917));
                            } else {
                                let _e5920 = spec_pow_v;
                                let _e5921 = direct_col;
                                let _e5923 = spec_gain;
                                local_163 = ((_e5920 * _e5921) * _e5923);
                            }
                            let _e5926 = local_163;
                            highlight = _e5926;
                            let _e5928 = base;
                            let _e5930 = metal;
                            let _e5933 = diffuse_scale;
                            let _e5935 = diffuse_light;
                            let _e5937 = specular_colour;
                            let _e5938 = reflection_1;
                            let _e5939 = highlight;
                            let _e5943 = emissive;
                            colour_2 = (((((_e5928 * (1f - _e5930)) * _e5933) * _e5935) + (_e5937 * (_e5938 + _e5939))) + _e5943);
                            let _e5945 = kAllowOpaqueMats;
                            let _e5946 = kIsInstPass;
                            let _e5950 = klass;
                            if ((_e5945 && !((kMobileFast && _e5946))) && (_e5950 == kTyre)) {
                                {
                                    let _e5953 = nh_3;
                                    let _e5954 = nh_3;
                                    nh2_ = (_e5953 * _e5954);
                                    let _e5957 = nh2_;
                                    let _e5958 = nh2_;
                                    let _e5960 = nh_3;
                                    let _e5964 = ndl;
                                    let _e5966 = lit_2;
                                    rubber_spec = (((((_e5957 * _e5958) * _e5960) * 0.16f) * _e5964) * _e5966);
                                    let _e5969 = omv_std2_;
                                    let _e5970 = omv_std;
                                    rubber_rim = ((_e5969 * _e5970) * 0.06f);
                                    if kMobileFast {
                                        let _e5975 = diffuse_light;
                                        local_164 = _e5975;
                                    } else {
                                        let _e5976 = n_6;
                                        let _e5978 = env(_e5976, 5f);
                                        local_164 = _e5978;
                                    }
                                    let _e5980 = local_164;
                                    tyre_env = _e5980;
                                    let _e5982 = colour_2;
                                    let _e5983 = direct_col;
                                    let _e5984 = rubber_spec;
                                    let _e5986 = tyre_env;
                                    let _e5987 = rubber_rim;
                                    let _e5989 = occlusion;
                                    colour_2 = (_e5982 + ((_e5983 * _e5984) + ((_e5986 * _e5987) * _e5989)));
                                }
                            }
                        }
                    }
                }
            }
            let _e5993 = frame;
            let _e6001 = flags;
            if ((kDriveMode || (_e5993.drive.w > 0.5f)) && ((kCarPassMode != 0i) || ((_e6001 & kFlagMirror) == 0u))) {
                {
                    let _e6007 = colour_2;
                    let _e6008 = eye_dist;
                    let _e6009 = view;
                    let _e6011 = up_3;
                    let _e6012 = key;
                    let _e6015 = apply_car_haze_dir(_e6007, _e6008, -(_e6009), _e6011, _e6012, 1f, false);
                    colour_2 = _e6015;
                }
            }
            let _e6016 = colour_2;
            let _e6017 = frame;
            colour_2 = (_e6016 * _e6017.options.x);
            let _e6021 = alpha_2;
            out_a = _e6021;
            let _e6026 = kAllowOpaqueMats;
            let _e6028 = klass;
            let _e6031 = flags;
            let _e6038 = flags;
            if (((((kLinearOut && kEnableSsr) && _e6026) && (_e6028 != kGlass)) && ((_e6031 & kFlagCutout) == 0u)) && ((kCarPassMode != 0i) || ((_e6038 & kFlagMirror) == 0u))) {
                {
                    let _e6044 = is_clearcoat;
                    if _e6044 {
                        {
                            let _e6045 = is_factory_matte;
                            if _e6045 {
                                local_165 = 0f;
                            } else {
                                let _e6048 = coat_mask;
                                local_165 = clamp((0.52f * _e6048), 0f, 0.58f);
                            }
                            let _e6054 = local_165;
                            out_a = _e6054;
                        }
                    } else {
                        let _e6055 = klass;
                        let _e6057 = submat;
                        if ((_e6055 == kChrome) && (_e6057 != 24u)) {
                            {
                                out_a = 0.95f;
                            }
                        } else {
                            let _e6062 = klass;
                            let _e6064 = submat;
                            if ((_e6062 == kOpaque) && (_e6064 == 26u)) {
                                {
                                    out_a = 0.7f;
                                }
                            } else {
                                let _e6069 = klass;
                                if (_e6069 == kRim) {
                                    {
                                        let _e6071 = submat;
                                        if (_e6071 == 1u) {
                                            local_167 = 0.85f;
                                        } else {
                                            let _e6075 = submat;
                                            let _e6078 = submat;
                                            if ((_e6075 == 2u) || (_e6078 == 14u)) {
                                                local_166 = 0f;
                                            } else {
                                                local_166 = 0.45f;
                                            }
                                            let _e6085 = local_166;
                                            local_167 = _e6085;
                                        }
                                        let _e6087 = local_167;
                                        out_a = _e6087;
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
            let _e6089 = colour_2;
            let _e6090 = out_rgb(_e6089);
            encoded_rgb = _e6090;
            let _e6092 = post_premul;
            if _e6092 {
                let _e6093 = encoded_rgb;
                let _e6094 = out_a;
                encoded_rgb = (_e6093 * _e6094);
            }
            let _e6096 = encoded_rgb;
            let _e6097 = out_a;
            out_color = vec4<f32>(_e6096.x, _e6096.y, _e6096.z, _e6097);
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
