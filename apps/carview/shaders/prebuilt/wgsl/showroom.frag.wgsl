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

fn spec_aa_power(p_8: f32, normal_var: f32) -> f32 {
    var p_9: f32;
    var normal_var_1: f32;
    var r2_: f32;
    var r2_aa: f32;

    p_9 = p_8;
    normal_var_1 = normal_var;
    let _e231 = p_9;
    r2_ = (2f / max((_e231 + 2f), 2.001f));
    let _e238 = r2_;
    let _e239 = normal_var_1;
    r2_aa = clamp((_e238 + _e239), 0.0001f, 0.99f);
    let _e246 = r2_aa;
    return max(((2f / _e246) - 2f), 2f);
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

fn drive_shadow(p_10: vec3<f32>, n_4: vec3<f32>, fast_1tap: bool) -> f32 {
    var p_11: vec3<f32>;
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

    p_11 = p_10;
    n_5 = n_4;
    fast_1tap_1 = fast_1tap;
    let _e234 = frame;
    if (_e234.shadow.x < 0.5f) {
        return 1f;
    }
    if (kMobileFast && (kCarPassMode == 1i)) {
        {
            let _e243 = frame;
            let _e245 = p_11;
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
                    let _e293 = p_11;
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
    let _e425 = p_11;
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
            let _e491 = p_11;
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
            let _e565 = p_11;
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
            let _e641 = p_11;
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

fn mfd_seg_h(p_12: vec2<f32>, c_6: vec2<f32>, hw: f32, hh: f32) -> f32 {
    var p_13: vec2<f32>;
    var c_7: vec2<f32>;
    var hw_1: f32;
    var hh_1: f32;
    var d_1: vec2<f32>;

    p_13 = p_12;
    c_7 = c_6;
    hw_1 = hw;
    hh_1 = hh;
    let _e236 = p_13;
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

fn mfd_seg_v(p_14: vec2<f32>, c_8: vec2<f32>, hw_2: f32, hh_2: f32) -> f32 {
    var p_15: vec2<f32>;
    var c_9: vec2<f32>;
    var hw_3: f32;
    var hh_3: f32;
    var d_2: vec2<f32>;

    p_15 = p_14;
    c_9 = c_8;
    hw_3 = hw_2;
    hh_3 = hh_2;
    let _e236 = p_15;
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

fn mfd_digit(p_16: vec2<f32>, digit: i32) -> f32 {
    var p_17: vec2<f32>;
    var digit_1: i32;
    var kMask: array<i32, 12> = array<i32, 12>(63i, 6i, 91i, 79i, 102i, 109i, 125i, 7i, 127i, 111i, 55i, 80i);
    var m: i32;
    var v_3: f32 = 0f;

    p_17 = p_16;
    digit_1 = digit;
    let _e246 = digit_1;
    let _e251 = kMask[clamp(_e246, 0i, 11i)];
    m = _e251;
    let _e255 = m;
    if ((_e255 & 1i) != 0i) {
        let _e260 = v_3;
        let _e261 = p_17;
        let _e267 = mfd_seg_h(_e261, vec2<f32>(0.5f, 0.88f), 0.34f, 0.075f);
        v_3 = max(_e260, _e267);
    }
    let _e269 = m;
    if ((_e269 & 2i) != 0i) {
        let _e274 = v_3;
        let _e275 = p_17;
        let _e281 = mfd_seg_v(_e275, vec2<f32>(0.84f, 0.69f), 0.09f, 0.21f);
        v_3 = max(_e274, _e281);
    }
    let _e283 = m;
    if ((_e283 & 4i) != 0i) {
        let _e288 = v_3;
        let _e289 = p_17;
        let _e295 = mfd_seg_v(_e289, vec2<f32>(0.84f, 0.31f), 0.09f, 0.21f);
        v_3 = max(_e288, _e295);
    }
    let _e297 = m;
    if ((_e297 & 8i) != 0i) {
        let _e302 = v_3;
        let _e303 = p_17;
        let _e309 = mfd_seg_h(_e303, vec2<f32>(0.5f, 0.12f), 0.34f, 0.075f);
        v_3 = max(_e302, _e309);
    }
    let _e311 = m;
    if ((_e311 & 16i) != 0i) {
        let _e316 = v_3;
        let _e317 = p_17;
        let _e323 = mfd_seg_v(_e317, vec2<f32>(0.16f, 0.31f), 0.09f, 0.21f);
        v_3 = max(_e316, _e323);
    }
    let _e325 = m;
    if ((_e325 & 32i) != 0i) {
        let _e330 = v_3;
        let _e331 = p_17;
        let _e337 = mfd_seg_v(_e331, vec2<f32>(0.16f, 0.69f), 0.09f, 0.21f);
        v_3 = max(_e330, _e337);
    }
    let _e339 = m;
    if ((_e339 & 64i) != 0i) {
        let _e344 = v_3;
        let _e345 = p_17;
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
    var dndx_c: vec3<f32>;
    var dndy_c: vec3<f32>;
    var geom_spec_var: f32;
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
    var g_fw: f32;
    var local_59: f32;
    var g_a2c: f32;
    var paint_col: vec3<f32>;
    var is_inst_paint: bool;
    var local_60: f32;
    var inst_fin_enc: f32;
    var use_reg: bool;
    var local_61: vec4<f32>;
    var reg_fin: vec4<f32>;
    var local_62: vec4<f32>;
    var reg_tt: vec4<f32>;
    var local_63: i32;
    var local_64: i32;
    var local_65: i32;
    var local_66: i32;
    var local_67: i32;
    var local_68: i32;
    var local_69: i32;
    var local_70: i32;
    var local_71: i32;
    var finish: i32;
    var xml_paint_scale: f32;
    var use_matte_ubo: bool;
    var local_72: f32;
    var m_fidx: f32;
    var local_73: f32;
    var m_fscl: f32;
    var local_74: f32;
    var m_cube: f32;
    var m_f0_: f32;
    var local_75: f32;
    var m_p2_: f32;
    var sin2_t: f32;
    var cos_t: f32;
    var tt_scale: f32;
    var tt_bias: f32;
    var tt_pow: f32;
    var fres: f32;
    var an_c: vec3<f32>;
    var local_76: vec2<f32>;
    var local_77: vec2<f32>;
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
    var local_78: vec3<f32>;
    var local_79: vec3<f32>;
    var m_scale: f32;
    var m_pow: f32;
    var m_bias: f32;
    var m_t: f32;
    var inst_flop: vec3<f32>;
    var m_t_1: f32;
    var local_80: vec3<f32>;
    var texel: vec3<f32>;
    var liv: vec4<f32>;
    var mask_a: f32;
    var local_81: f32;
    var is_red_1: bool;
    var is_amber_1: bool;
    var opacity_1: f32;
    var local_82: vec3<f32>;
    var lens_tex_1: vec3<f32>;
    var local_83: vec3<f32>;
    var local_84: vec3<f32>;
    var trans_1: vec3<f32>;
    var local_85: f32;
    var local_86: f32;
    var local_87: f32;
    var local_88: f32;
    var is_windshield: bool;
    var is_instrument_glass: bool;
    var cockpit_interior_glass: bool;
    var local_89: f32;
    var raw_wtint: f32;
    var local_90: f32;
    var local_91: f32;
    var wtint: f32;
    var local_92: f32;
    var local_93: f32;
    var local_94: f32;
    var local_95: f32;
    var win_dmg: f32 = 0f;
    var guv: vec2<f32>;
    var gt: vec4<f32>;
    var tempered: bool;
    var crack_rgb: f32;
    var spider_uv: vec2<f32>;
    var sp: vec3<f32>;
    var dmg_vis: f32;
    var vein: f32;
    var local_96: vec3<f32>;
    var lamp_emissive: bool;
    var local_97: f32;
    var local_98: f32;
    var local_99: f32;
    var lamp_alive: f32 = 1f;
    var is_front: bool;
    var is_left: bool;
    var local_100: f32;
    var local_101: f32;
    var local_102: f32;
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
    var local_103: f32;
    var local_104: vec3<f32>;
    var head_amt: f32;
    var gauge_scale: f32;
    var gauge_night_atten: f32;
    var local_105: f32;
    var needle_emit: f32;
    var local_106: f32;
    var local_107: vec2<f32>;
    var muv_2: vec2<f32>;
    var mfd_lit: vec3<f32>;
    var local_108: f32;
    var mfd_gain: f32;
    var local_109: vec3<f32>;
    var dial_bg: vec3<f32>;
    var local_110: vec3<f32>;
    var mark: vec3<f32>;
    var local_111: f32;
    var dial_emit: f32;
    var local_112: f32;
    var local_113: vec3<f32>;
    var fallback_col: vec3<f32>;
    var surround_a: f32;
    var mint_excess: f32;
    var keep_dial: f32;
    var local_114: vec3<f32>;
    var tyre_dirt_amt: f32 = 0f;
    var td_bits: u32;
    var local_115: f32;
    var mud_n: f32;
    var mud: f32;
    var local_116: vec3<f32>;
    var local_117: vec3<f32>;
    var local_118: vec3<f32>;
    var local_119: vec3<f32>;
    var local_120: vec3<f32>;
    var rim_default: vec3<f32>;
    var local_121: vec3<f32>;
    var rim_xml_tint: vec3<f32>;
    var is_brake_or_hub: bool;
    var is_rim_painted: bool;
    var local_122: vec3<f32>;
    var rim_paint: vec3<f32>;
    var wblur: f32;
    var blur_vis: f32;
    var local_123: vec4<f32>;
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
    var local_124: f32;
    var wblur_1: f32;
    var blur_vis_1: f32;
    var local_125: vec4<f32>;
    var btex_1: vec4<f32>;
    var duv_2: vec2<f32>;
    var acc_1: vec3<f32>;
    var span_1: f32;
    var k_2: i32 = -3i;
    var a_4: f32;
    var ca_1: f32;
    var sa_1: f32;
    var ruv_1: vec2<f32>;
    var local_126: vec3<f32>;
    var local_127: f32;
    var cf_weave: f32;
    var local_128: f32;
    var local_129: f32;
    var local_130: f32;
    var local_131: vec3<f32>;
    var local_132: vec3<f32>;
    var local_133: vec3<f32>;
    var ao_r: vec3<f32>;
    var local_134: vec3<f32>;
    var ao: vec3<f32>;
    var local_135: vec3<f32>;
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
    var local_136: f32;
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
    var local_137: f32;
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
    var local_138: vec3<f32>;
    var local_139: vec3<f32>;
    var local_140: vec3<f32>;
    var sun_col_1: vec3<f32>;
    var local_141: vec3<f32>;
    var sky_col: vec3<f32>;
    var local_142: vec3<f32>;
    var gnd_col_1: vec3<f32>;
    var local_143: vec3<f32>;
    var world_gnd_bounce: vec3<f32>;
    var local_144: f32;
    var shadow_scale: f32;
    var fast_car_sh: bool;
    var local_145: f32;
    var raw_lit: f32;
    var term_w: f32;
    var sh_u: f32;
    var local_146: f32;
    var sh_t: f32;
    var sh_amb_tint: vec3<f32>;
    var local_147: f32;
    var car_ibl_amb: f32;
    var skip_inst_glass_lights: bool;
    var local_148: i32;
    var local_149: i32;
    var hl_cap: i32;
    var hl_count: i32;
    var hl_night: f32;
    var local_150: f32;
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
    var local_151: i32;
    var dyn_cap: i32;
    var dyn_count: i32;
    var dyn_diff: vec3<f32> = vec3(0f);
    var std_pow: f32;
    var dyn_coat_alpha: f32;
    var local_152: f32;
    var day_sun_k: f32;
    var i_4: i32 = 0i;
    var lpos: vec3<f32>;
    var radius_1: f32;
    var to_l: vec3<f32>;
    var d2_2: f32;
    var r2_1: f32;
    var dist_1: f32;
    var L: vec3<f32>;
    var ndl_l: f32;
    var ratio: f32;
    var win: f32;
    var att_1: f32;
    var raw_lc: vec3<f32>;
    var is_red_brake: bool;
    var local_153: f32;
    var dyn_day_atten: f32;
    var lcol: vec3<f32>;
    var spec_s: f32;
    var H_l: vec3<f32>;
    var nh_l: f32;
    var local_154: f32;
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
    var cov_p: f32;
    var cov_e: f32;
    var cov_spec: vec3<f32>;
    var F_cov: f32;
    var local_155: f32;
    var lens_ps: f32;
    var lens_diff: vec3<f32>;
    var cov_emit: vec3<f32> = vec3(0f);
    var peak_1: f32;
    var lens_detail_1: f32;
    var ang_1: f32;
    var cov_hdr_gain: f32;
    var local_156: f32;
    var is_red_2: bool;
    var is_amber_2: bool;
    var F_cov_1: f32;
    var local_157: vec3<f32>;
    var local_158: vec3<f32>;
    var lens_diff_1: vec3<f32>;
    var cockpit_interior_glass_1: bool;
    var drive_ext_glass: bool;
    var omv_g: f32;
    var omv_g2_: f32;
    var local_159: f32;
    var local_160: f32;
    var local_161: f32;
    var F_glass: f32;
    var local_162: f32;
    var glass_spec_s: f32;
    var local_163: f32;
    var local_164: f32;
    var glass_refl_damp: f32;
    var raw_glass_env: vec3<f32>;
    var glass_occ: f32;
    var glass_refl: vec3<f32>;
    var glass_p: f32;
    var glass_e: f32;
    var local_165: f32;
    var sun_glass_spec: vec3<f32>;
    var glass_spec: vec3<f32>;
    var crack_scatter: vec3<f32>;
    var local_166: f32;
    var glass_premul: f32;
    var local_167: f32;
    var local_168: vec3<f32>;
    var n_coat: vec3<f32>;
    var peel_fade: f32;
    var an_p: vec3<f32>;
    var local_169: vec2<f32>;
    var local_170: vec2<f32>;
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
    var local_171: f32;
    var f0_ratio: f32;
    var local_172: f32;
    var F0_coat: f32;
    var omv_c: f32;
    var omv_c2_: f32;
    var oml_c: f32;
    var oml_c2_: f32;
    var local_173: f32;
    var coat_fres_v: f32;
    var F_coat_v: f32;
    var F_coat_l: f32;
    var up_coat: f32;
    var local_174: f32;
    var mat_cc_scale: f32;
    var local_175: f32;
    var local_176: f32;
    var coat_env_scale: f32;
    var local_177: f32;
    var local_178: f32;
    var coat_env_lod: f32;
    var local_179: vec3<f32>;
    var coat_refl: vec3<f32>;
    var local_180: f32;
    var local_181: f32;
    var coat_rough: f32;
    var coat_rough_aa: f32;
    var coat_spec_scale: f32;
    var coat_ggx: f32;
    var xml_spec1_: f32 = 0f;
    var p1_raw: f32;
    var p1_aa: f32;
    var p1_e: f32;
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
    var s2_alpha_aa: f32;
    var lobe_mid: f32;
    var lobe_broad: f32 = 0f;
    var s3_gain: f32;
    var s3_alpha: f32;
    var s3_alpha_aa: f32;
    var flake_tint: vec3<f32>;
    var glint: f32;
    var rad_v: vec3<f32>;
    var rlen: f32;
    var local_184: vec3<f32>;
    var R_axis: vec3<f32>;
    var T_axis: vec3<f32>;
    var rotor_at: f32;
    var rotor_ab: f32;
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
    var std_env_lod: f32;
    var local_191: vec3<f32>;
    var reflection_1: vec3<f32>;
    var spec_exp: f32;
    var spec_gain: f32;
    var spec_exp_aa: f32;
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
            let _e560 = dpdx(_e559);
            dndx_c = _e560;
            let _e562 = n_smooth;
            let _e563 = dpdy(_e562);
            dndy_c = _e563;
            let _e567 = dndx_c;
            let _e568 = dndx_c;
            let _e570 = dndy_c;
            let _e571 = dndy_c;
            geom_spec_var = min(0.18f, (0.25f * (dot(_e567, _e568) + dot(_e570, _e571))));
            let _e577 = n_smooth;
            n_6 = _e577;
            let _e589 = flags;
            let _e593 = kIsInstPass;
            need_tb_nm = (((_e589 & kFlagNormalMap) != 0u) && !((kMobileFast && _e593)));
            let _e598 = kAllowOpaqueMats;
            let _e599 = kIsInstPass;
            let _e603 = need_tb_nm;
            let _e604 = klass;
            let _e608 = kIsInstPass;
            let _e610 = flags;
            let _e618 = klass;
            let _e621 = klass;
            let _e623 = submat;
            let _e626 = submat;
            if ((_e598 && !((kMobileFast && _e599))) && (((_e603 || ((_e604 == kPaint) && ((!(kMobileFast) && kEnableCarDetail) || (!(_e608) && ((_e610 & kFlagCarbonTex) != 0u))))) || (_e618 == kCarbon)) || ((_e621 == kRim) && ((_e623 == 3u) || (_e626 == 13u))))) {
                {
                    let _e633 = n_6;
                    if (abs(_e633.y) < 0.95f) {
                        local_53 = vec3<f32>(0f, 1f, 0f);
                    } else {
                        local_53 = vec3<f32>(1f, 0f, 0f);
                    }
                    let _e647 = local_53;
                    up_ref = _e647;
                    let _e649 = up_ref;
                    let _e650 = n_6;
                    let _e656 = safe_unit(cross(_e649, _e650), vec3<f32>(1f, 0f, 0f));
                    T_fb = _e656;
                    let _e658 = n_6;
                    let _e659 = T_fb;
                    B_fb = cross(_e658, _e659);
                    let _e662 = v_tangent_1;
                    let _e663 = v_tangent_1;
                    let _e667 = v_bitangent_1;
                    let _e668 = v_bitangent_1;
                    if ((dot(_e662, _e663) > 0.0001f) && (dot(_e667, _e668) > 0.0001f)) {
                        {
                            let _e673 = v_tangent_1;
                            let _e674 = n_6;
                            let _e675 = v_tangent_1;
                            let _e676 = n_6;
                            let _e680 = T_fb;
                            let _e681 = safe_unit((_e673 - (_e674 * dot(_e675, _e676))), _e680);
                            T_frame = _e681;
                            let _e682 = v_bitangent_1;
                            let _e683 = n_6;
                            let _e684 = v_bitangent_1;
                            let _e685 = n_6;
                            let _e689 = B_fb;
                            let _e690 = safe_unit((_e682 - (_e683 * dot(_e684, _e685))), _e689);
                            B_frame = _e690;
                        }
                    } else {
                        {
                            let _e691 = T_fb;
                            T_frame = _e691;
                            let _e692 = B_fb;
                            B_frame = _e692;
                        }
                    }
                }
            }
            let _e693 = kAllowOpaqueMats;
            let _e696 = need_tb_nm;
            if ((_e693 && !(kEnvProbe)) && _e696) {
                {
                    let _e698 = klass;
                    if (_e698 == kCarbon) {
                        let _e700 = cf_uv_tex;
                        local_55 = _e700;
                    } else {
                        let _e701 = flags;
                        if ((_e701 & kFlagNormalUv1_) != 0u) {
                            let _e705 = v_uv1_1;
                            local_54 = _e705;
                        } else {
                            let _e706 = v_uv0_1;
                            local_54 = _e706;
                        }
                        let _e708 = local_54;
                        local_55 = _e708;
                    }
                    let _e710 = local_55;
                    nm_uv = _e710;
                    let _e712 = nm_uv;
                    let _e713 = textureSample(normal_map_tex, normal_map_smp, _e712);
                    nm_xy = ((_e713.xy * 2f) - vec2(1f));
                    let _e721 = klass;
                    if (_e721 == kInterior) {
                        local_57 = 0.5f;
                    } else {
                        let _e724 = klass;
                        if (_e724 == kTyre) {
                            local_56 = 1.15f;
                        } else {
                            local_56 = 1f;
                        }
                        let _e729 = local_56;
                        local_57 = _e729;
                    }
                    let _e731 = local_57;
                    nm_strength = _e731;
                    let _e733 = nm_xy;
                    let _e734 = nm_strength;
                    nm_xy = (_e733 * _e734);
                    let _e737 = nm_xy;
                    let _e738 = nm_xy;
                    nz = sqrt(max((1f - dot(_e737, _e738)), 0.04f));
                    let _e745 = T_frame;
                    let _e746 = nm_xy;
                    let _e749 = B_frame;
                    let _e750 = nm_xy;
                    let _e754 = n_6;
                    let _e755 = nz;
                    n_6 = normalize((((_e745 * _e746.x) + (_e749 * _e750.y)) + (_e754 * _e755)));
                }
            }
            let _e759 = view;
            let _e761 = n_6;
            r = reflect(-(_e759), _e761);
            let _e764 = n_6;
            let _e765 = view;
            nv = clamp(dot(_e764, _e765), 0f, 1f);
            let _e771 = flags;
            if ((_e771 & kFlagFlat) != 0u) {
                let _e775 = draw_tint;
                local_58 = _e775.xyz;
            } else {
                let _e777 = t0_;
                local_58 = _e777.xyz;
            }
            let _e780 = local_58;
            base = _e780;
            let _e815 = kAllowOpaqueMats;
            let _e816 = flags;
            if (_e815 && ((_e816 & kFlagGrille) != 0u)) {
                {
                    let _e821 = flags;
                    if ((_e821 & kFlagCutout) != 0u) {
                        {
                            let _e825 = t1_;
                            let _e827 = fwidth(_e825.w);
                            g_fw = clamp(max(_e827, 0.0001f), 0.015f, 0.16f);
                            let _e834 = t1_;
                            if (_e834.w >= 0.85f) {
                                local_59 = 1f;
                            } else {
                                let _e839 = t1_;
                                let _e843 = g_fw;
                                local_59 = clamp((((_e839.w - 0.35f) / _e843) + 0.5f), 0f, 1f);
                            }
                            let _e851 = local_59;
                            g_a2c = _e851;
                            let _e853 = t1_;
                            let _e857 = g_a2c;
                            if ((_e853.w < 0.35f) || (_e857 <= 0.004f)) {
                                discard;
                            }
                            let _e861 = g_a2c;
                            alpha_2 = _e861;
                        }
                    }
                    let _e862 = t1_;
                    base = _e862.xyz;
                }
            }
            let _e864 = kAllowOpaqueMats;
            let _e865 = klass;
            if (_e864 && (_e865 == kPaint)) {
                {
                    let _e868 = draw_tint;
                    paint_col = _e868.xyz;
                    let _e871 = kIsInstPass;
                    let _e872 = flags;
                    is_inst_paint = (_e871 || ((_e872 & kFlagInstanced) != 0u));
                    let _e878 = is_inst_paint;
                    let _e880 = v_instance_1;
                    let _e884 = global.car_instances[_e880].lamp_rgb[0];
                    if (_e878 && (_e884.w > 0.5f)) {
                        {
                            let _e890 = v_instance_1;
                            let _e894 = global.car_instances[_e890].lamp_rgb[0];
                            paint_col = _e894.xyz;
                        }
                    }
                    let _e896 = is_inst_paint;
                    if _e896 {
                        let _e897 = v_instance_1;
                        let _e899 = global.car_instances[_e897];
                        local_60 = _e899.stripe.w;
                    } else {
                        local_60 = 0f;
                    }
                    let _e904 = local_60;
                    inst_fin_enc = _e904;
                    let _e906 = kIsInstPass;
                    let _e908 = flags;
                    let _e913 = frame;
                    let _e921 = submat;
                    let _e925 = submat;
                    let _e929 = submat;
                    let _e934 = frame.region_finish[(_e929 - 1u)];
                    use_reg = ((((!(_e906) && (((_e908 & kFlagInstanced) == 0u) || (!(kDriveMode) && (_e913.drive.w < 0.5f)))) && (_e921 >= 1u)) && (_e925 <= 3u)) && (_e934.w > 0.5f));
                    let _e940 = use_reg;
                    if _e940 {
                        let _e941 = submat;
                        let _e946 = frame.region_finish[(_e941 - 1u)];
                        local_61 = _e946;
                    } else {
                        let _e947 = frame;
                        local_61 = _e947.paint_finish;
                    }
                    let _e950 = local_61;
                    reg_fin = _e950;
                    let _e952 = use_reg;
                    if _e952 {
                        let _e953 = submat;
                        let _e958 = frame.region_two_tone[(_e953 - 1u)];
                        local_62 = _e958;
                    } else {
                        let _e959 = frame;
                        local_62 = _e959.paint_two_tone;
                    }
                    let _e962 = local_62;
                    reg_tt = _e962;
                    let _e964 = kIsInstPass;
                    if _e964 {
                        let _e965 = inst_fin_enc;
                        if (_e965 > 0.5f) {
                            let _e968 = inst_fin_enc;
                            local_65 = (i32((_e968 + 0.5f)) - 1i);
                        } else {
                            let _e974 = draw;
                            if (_e974.params.w > 0.5f) {
                                let _e979 = draw;
                                local_64 = (i32((_e979.params.w + 0.5f)) - 1i);
                            } else {
                                let _e987 = flags;
                                if ((_e987 & kFlagMetallic) != 0u) {
                                    local_63 = 1i;
                                } else {
                                    local_63 = 0i;
                                }
                                let _e994 = local_63;
                                local_64 = _e994;
                            }
                            let _e996 = local_64;
                            local_65 = _e996;
                        }
                        let _e998 = local_65;
                        local_71 = _e998;
                    } else {
                        let _e999 = use_reg;
                        if _e999 {
                            let _e1000 = reg_fin;
                            local_70 = i32((_e1000.x + 0.5f));
                        } else {
                            let _e1005 = draw;
                            if (_e1005.params.w > 0.5f) {
                                let _e1010 = draw;
                                local_69 = (i32((_e1010.params.w + 0.5f)) - 1i);
                            } else {
                                let _e1018 = flags;
                                let _e1023 = frame;
                                if (((_e1018 & kFlagInstanced) == 0u) || (!(kDriveMode) && (_e1023.drive.w < 0.5f))) {
                                    let _e1030 = frame;
                                    local_68 = i32((_e1030.paint_finish.x + 0.5f));
                                } else {
                                    let _e1036 = inst_fin_enc;
                                    if (_e1036 > 0.5f) {
                                        let _e1039 = inst_fin_enc;
                                        local_67 = (i32((_e1039 + 0.5f)) - 1i);
                                    } else {
                                        let _e1045 = flags;
                                        if ((_e1045 & kFlagMetallic) != 0u) {
                                            local_66 = 1i;
                                        } else {
                                            local_66 = 0i;
                                        }
                                        let _e1052 = local_66;
                                        local_67 = _e1052;
                                    }
                                    let _e1054 = local_67;
                                    local_68 = _e1054;
                                }
                                let _e1056 = local_68;
                                local_69 = _e1056;
                            }
                            let _e1058 = local_69;
                            local_70 = _e1058;
                        }
                        let _e1060 = local_70;
                        local_71 = _e1060;
                    }
                    let _e1062 = local_71;
                    finish = _e1062;
                    let _e1064 = draw_tint;
                    xml_paint_scale = clamp(_e1064.w, 0.15f, 1.85f);
                    let _e1070 = finish;
                    if (_e1070 == 1i) {
                        {
                            flake_boost = 1f;
                            is_clearcoat = true;
                            paint_metallic = 1f;
                            paint_scale = 0.5f;
                            gloss = 0.94f;
                            reflectivity = 0.0465f;
                        }
                    } else {
                        let _e1079 = finish;
                        if (_e1079 == 2i) {
                            {
                                is_matte_paint = true;
                                let _e1083 = is_inst_paint;
                                let _e1085 = use_reg;
                                use_matte_ubo = (!(_e1083) && !(_e1085));
                                let _e1089 = use_matte_ubo;
                                if _e1089 {
                                    let _e1090 = frame;
                                    local_72 = clamp(_e1090.paint_shader_a.x, 1.05f, 2.6f);
                                } else {
                                    local_72 = 1.32f;
                                }
                                let _e1098 = local_72;
                                m_fidx = _e1098;
                                let _e1100 = use_matte_ubo;
                                if _e1100 {
                                    let _e1101 = frame;
                                    local_73 = clamp(_e1101.paint_shader_a.y, 0f, 1.2f);
                                } else {
                                    local_73 = 0.3f;
                                }
                                let _e1109 = local_73;
                                m_fscl = _e1109;
                                let _e1111 = use_matte_ubo;
                                if _e1111 {
                                    let _e1112 = frame;
                                    local_74 = clamp(_e1112.paint_shader_a.z, 0.05f, 1.2f);
                                } else {
                                    local_74 = 0.25f;
                                }
                                let _e1120 = local_74;
                                m_cube = _e1120;
                                let _e1122 = m_fidx;
                                let _e1125 = m_fidx;
                                m_f0_ = ((_e1122 - 1f) / (_e1125 + 1f));
                                let _e1130 = use_matte_ubo;
                                if _e1130 {
                                    let _e1131 = frame;
                                    local_75 = clamp(_e1131.paint_shader_b.y, 2f, 64f);
                                } else {
                                    local_75 = 12f;
                                }
                                let _e1139 = local_75;
                                m_p2_ = _e1139;
                                metal = 0.04f;
                                let _e1143 = m_p2_;
                                gloss = clamp((0.14f + (sqrt(_e1143) * 0.032f)), 0.14f, 0.42f);
                                let _e1151 = m_f0_;
                                let _e1152 = m_f0_;
                                let _e1154 = m_fscl;
                                let _e1158 = m_cube;
                                reflectivity = clamp(((((_e1151 * _e1152) * max(_e1154, 0.18f)) * max(_e1158, 0.2f)) * 1.4f), 0.012f, 0.065f);
                            }
                        } else {
                            let _e1167 = kIsInstPass;
                            let _e1169 = finish;
                            if (!(_e1167) && (_e1169 == 3i)) {
                                {
                                    let _e1174 = nv;
                                    let _e1175 = nv;
                                    sin2_t = (max((1f - (_e1174 * _e1175)), 0f) / 2.4025f);
                                    let _e1186 = sin2_t;
                                    cos_t = sqrt(max((1f - _e1186), 0f));
                                    let _e1192 = reg_fin;
                                    tt_scale = max(_e1192.y, 0.15f);
                                    let _e1197 = reg_fin;
                                    tt_bias = _e1197.z;
                                    let _e1200 = reg_tt;
                                    tt_pow = max(_e1200.w, 1f);
                                    let _e1206 = cos_t;
                                    let _e1208 = tt_pow;
                                    let _e1216 = tt_scale;
                                    let _e1221 = tt_bias;
                                    fres = clamp(((pow((1f - _e1206), clamp((_e1208 * 0.25f), 0.8f, 5f)) * (1.35f + (_e1216 * 2.2f))) + _e1221), 0f, 1f);
                                    let _e1227 = paint_col;
                                    let _e1228 = reg_tt;
                                    let _e1230 = fres;
                                    paint_col = mix(_e1227, _e1228.xyz, vec3(_e1230));
                                    flake_boost = 1.15f;
                                    is_clearcoat = true;
                                    paint_metallic = 1f;
                                    paint_scale = 0.5f;
                                    gloss = 0.95f;
                                    reflectivity = 0.0465f;
                                }
                            } else {
                                let _e1239 = finish;
                                if (_e1239 == 4i) {
                                    {
                                        metal = 0.94f;
                                        gloss = 0.97f;
                                        reflectivity = 0.72f;
                                    }
                                } else {
                                    let _e1245 = kIsInstPass;
                                    let _e1247 = finish;
                                    if (!(_e1245) && (_e1247 == 5i)) {
                                        {
                                            let _e1251 = n_6;
                                            an_c = abs(_e1251);
                                            let _e1254 = an_c;
                                            let _e1256 = an_c;
                                            let _e1259 = an_c;
                                            let _e1261 = an_c;
                                            if ((_e1254.y >= _e1256.x) && (_e1259.y >= _e1261.z)) {
                                                let _e1265 = v_local_pos_1;
                                                local_77 = _e1265.xz;
                                            } else {
                                                let _e1267 = an_c;
                                                let _e1269 = an_c;
                                                if (_e1267.x >= _e1269.z) {
                                                    let _e1272 = v_local_pos_1;
                                                    local_76 = _e1272.zy;
                                                } else {
                                                    let _e1274 = v_local_pos_1;
                                                    local_76 = _e1274.xy;
                                                }
                                                let _e1277 = local_76;
                                                local_77 = _e1277;
                                            }
                                            let _e1279 = local_77;
                                            cuv = _e1279;
                                            let _e1281 = flags;
                                            if ((_e1281 & kFlagCarbonTex) != 0u) {
                                                {
                                                    let _e1285 = cuv;
                                                    cf_uv = (_e1285 * 12f);
                                                    let _e1289 = cf_uv;
                                                    let _e1290 = textureSample(slot1_tex, slot1_smp, _e1289);
                                                    cf_tex = _e1290;
                                                    let _e1292 = cf_uv;
                                                    let _e1293 = textureSample(normal_map_tex, normal_map_smp, _e1292);
                                                    cf_nm = (((_e1293.xy * 2f) - vec2(1f)) * 0.85f);
                                                    let _e1304 = cf_nm;
                                                    let _e1305 = cf_nm;
                                                    cf_nz = sqrt(max((1f - dot(_e1304, _e1305)), 0.04f));
                                                    let _e1312 = T_frame;
                                                    let _e1313 = cf_nm;
                                                    let _e1316 = B_frame;
                                                    let _e1317 = cf_nm;
                                                    let _e1321 = n_6;
                                                    let _e1322 = cf_nz;
                                                    n_6 = normalize((((_e1312 * _e1313.x) + (_e1316 * _e1317.y)) + (_e1321 * _e1322)));
                                                    let _e1326 = view;
                                                    let _e1328 = n_6;
                                                    r = reflect(-(_e1326), _e1328);
                                                    let _e1330 = n_6;
                                                    let _e1331 = view;
                                                    nv = clamp(dot(_e1330, _e1331), 0f, 1f);
                                                    let _e1336 = paint_col;
                                                    let _e1339 = paint_col;
                                                    let _e1342 = cf_tex;
                                                    paint_col = mix((_e1336 * 0.22f), (_e1339 * 0.62f), vec3(_e1342.w));
                                                }
                                            } else {
                                                {
                                                    let _e1346 = v_local_pos_1;
                                                    let _e1350 = v_local_pos_1;
                                                    wuv = ((_e1346.xz * 55f) + (_e1350.yy * 55f));
                                                    let _e1356 = wuv;
                                                    let _e1359 = wuv;
                                                    weave = (sin(_e1356.x) * cos(_e1359.y));
                                                    let _e1364 = paint_col;
                                                    let _e1367 = paint_col;
                                                    let _e1372 = weave;
                                                    paint_col = mix((_e1364 * 0.22f), (_e1367 * 0.52f), vec3((0.5f + (0.5f * _e1372))));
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
                                        let _e1383 = kAllowFullSpecial;
                                        let _e1384 = finish;
                                        if (_e1383 && (_e1384 == 6i)) {
                                            {
                                                let _e1388 = v_local_pos_1;
                                                let _e1392 = v_local_pos_1;
                                                let _e1396 = fbm((_e1392.xz * 6f));
                                                ring = sin((((_e1388.z * 16f) + (_e1396 * 4f)) * 3.14159f));
                                                let _e1404 = paint_col;
                                                let _e1407 = paint_col;
                                                let _e1412 = ring;
                                                paint_col = mix((_e1404 * 0.45f), (_e1407 * 1.05f), vec3((0.5f + (0.5f * _e1412))));
                                                is_clearcoat = true;
                                                paint_metallic = 0f;
                                                paint_scale = 1f;
                                                gloss = 0.78f;
                                                reflectivity = 0.047f;
                                            }
                                        } else {
                                            let _e1422 = kAllowFullSpecial;
                                            let _e1423 = finish;
                                            if (_e1422 && (_e1423 == 7i)) {
                                                {
                                                    let _e1427 = v_local_pos_1;
                                                    let _e1431 = v_local_pos_1;
                                                    let _e1437 = fbm(((_e1427.xz * 3.2f) + vec2((_e1431.y * 2.4f))));
                                                    c1_ = _e1437;
                                                    let _e1439 = v_local_pos_1;
                                                    let _e1443 = v_local_pos_1;
                                                    let _e1452 = fbm((((_e1439.xz * 5.8f) - vec2((_e1443.y * 3.1f))) + vec2(7.3f)));
                                                    c2_ = _e1452;
                                                    let _e1454 = paint_col;
                                                    dark_c = (_e1454 * 0.3f);
                                                    let _e1458 = paint_col;
                                                    let _e1459 = reg_tt;
                                                    mid_c = mix(_e1458, _e1459.xyz, vec3(0.6f));
                                                    let _e1465 = c1_;
                                                    if (_e1465 < 0.42f) {
                                                        let _e1468 = dark_c;
                                                        local_79 = _e1468;
                                                    } else {
                                                        let _e1469 = c2_;
                                                        if (_e1469 > 0.56f) {
                                                            let _e1472 = mid_c;
                                                            local_78 = _e1472;
                                                        } else {
                                                            let _e1473 = paint_col;
                                                            local_78 = _e1473;
                                                        }
                                                        let _e1475 = local_78;
                                                        local_79 = _e1475;
                                                    }
                                                    let _e1477 = local_79;
                                                    paint_col = _e1477;
                                                    metal = 0f;
                                                    gloss = 0.18f;
                                                    reflectivity = 0.02f;
                                                }
                                            } else {
                                                {
                                                    is_clearcoat = true;
                                                    reflectivity = 0.047f;
                                                    gloss = 0.95f;
                                                    let _e1484 = flags;
                                                    if ((_e1484 & kFlagMetallic) != 0u) {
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
                    let _e1491 = use_reg;
                    let _e1493 = finish;
                    let _e1496 = finish;
                    let _e1500 = finish;
                    if (!(_e1491) && (((_e1493 == 0i) || (_e1496 == 1i)) || (_e1500 == 2i))) {
                        {
                            let _e1505 = kIsInstPass;
                            let _e1507 = flags;
                            if (!(_e1505) && ((_e1507 & kFlagInstanced) == 0u)) {
                                {
                                    let _e1512 = frame;
                                    m_scale = _e1512.paint_shader_d.y;
                                    let _e1516 = m_scale;
                                    if (_e1516 > 0.001f) {
                                        {
                                            let _e1519 = frame;
                                            m_pow = clamp(_e1519.paint_shader_c.w, 0.25f, 16f);
                                            let _e1526 = frame;
                                            m_bias = _e1526.paint_shader_d.x;
                                            let _e1531 = nv;
                                            let _e1533 = m_pow;
                                            let _e1535 = m_scale;
                                            let _e1537 = m_bias;
                                            m_t = clamp(((pow((1f - _e1531), _e1533) * _e1535) + _e1537), 0f, 1f);
                                            let _e1543 = paint_col;
                                            let _e1544 = frame;
                                            let _e1547 = m_t;
                                            let _e1549 = t0_;
                                            paint_col = mix(_e1543, _e1544.paint_shader_c.xyz, vec3((_e1547 * (1f - _e1549.w))));
                                        }
                                    }
                                }
                            } else {
                                let _e1555 = finish;
                                if (_e1555 == 1i) {
                                    {
                                        let _e1558 = paint_col;
                                        inst_flop = (_e1558 * vec3<f32>(0.58f, 0.6f, 0.68f));
                                        let _e1566 = nv;
                                        m_t_1 = clamp((pow((1f - _e1566), 3.2f) * 0.28f), 0f, 0.45f);
                                        let _e1576 = paint_col;
                                        let _e1577 = inst_flop;
                                        let _e1578 = m_t_1;
                                        let _e1580 = t0_;
                                        paint_col = mix(_e1576, _e1577, vec3((_e1578 * (1f - _e1580.w))));
                                    }
                                }
                            }
                        }
                    }
                    let _e1586 = flags;
                    if ((_e1586 & kFlagStripe) != 0u) {
                        let _e1590 = t0_;
                        let _e1592 = stripe_rgb;
                        local_80 = (_e1590.xyz * _e1592);
                    } else {
                        let _e1594 = t0_;
                        local_80 = _e1594.xyz;
                    }
                    let _e1597 = local_80;
                    texel = _e1597;
                    let _e1599 = paint_col;
                    let _e1600 = texel;
                    let _e1601 = t0_;
                    base = mix(_e1599, _e1600, vec3(_e1601.w));
                    let _e1605 = use_reg;
                    let _e1607 = draw;
                    let _e1613 = finish;
                    let _e1616 = finish;
                    let _e1620 = finish;
                    let _e1625 = xml_paint_scale;
                    if (((!(_e1605) && (_e1607.params.w <= 0.5f)) && (((_e1613 == 0i) || (_e1616 == 1i)) || (_e1620 == 2i))) && (abs((_e1625 - 1f)) > 0.01f)) {
                        {
                            let _e1632 = xml_paint_scale;
                            paint_scale = _e1632;
                        }
                    }
                    let _e1633 = paint_metallic;
                    let _e1635 = t0_;
                    paint_metallic = (_e1633 * (1f - _e1635.w));
                    let _e1639 = paint_scale;
                    let _e1641 = t0_;
                    paint_scale = mix(_e1639, 1f, _e1641.w);
                    let _e1644 = flags;
                    if ((_e1644 & kFlagRaceLivery) != 0u) {
                        {
                            let _e1648 = t0_;
                            base = _e1648.xyz;
                            paint_metallic = 0f;
                            paint_scale = 1f;
                        }
                    }
                    let _e1652 = kIsInstPass;
                    if !(_e1652) {
                        {
                            let _e1654 = flags;
                            let _e1658 = frame;
                            if (((_e1654 & kFlagLivery) != 0u) && (_e1658.options.z > 1.5f)) {
                                {
                                    let _e1664 = v_uv0_1;
                                    let _e1665 = textureSample(livery_tex, livery_smp, _e1664);
                                    liv = _e1665;
                                    let _e1667 = liv;
                                    let _e1670 = t0_;
                                    mask_a = (_e1667.w * (1f - _e1670.w));
                                    let _e1675 = base;
                                    let _e1676 = liv;
                                    let _e1678 = mask_a;
                                    base = mix(_e1675, _e1676.xyz, vec3(_e1678));
                                    let _e1681 = paint_metallic;
                                    let _e1683 = mask_a;
                                    paint_metallic = (_e1681 * (1f - (_e1683 * 0.85f)));
                                    let _e1688 = paint_scale;
                                    let _e1690 = mask_a;
                                    paint_scale = mix(_e1688, 1f, _e1690);
                                    let _e1692 = metal;
                                    let _e1694 = mask_a;
                                    metal = mix(_e1692, 0.04f, (_e1694 * 0.85f));
                                    let _e1698 = gloss;
                                    let _e1700 = mask_a;
                                    gloss = mix(_e1698, 0.9f, (_e1700 * 0.75f));
                                }
                            } else {
                                let _e1704 = flags;
                                let _e1708 = frame;
                                if (((_e1704 & kFlagLivery) != 0u) && (_e1708.options.z > 0.5f)) {
                                    {
                                        let _e1714 = base;
                                        let _e1720 = v_uv0_1;
                                        let _e1721 = textureSample(livery_tex, livery_smp, _e1720);
                                        let _e1725 = t0_;
                                        base = mix(_e1714, vec3<f32>(1f, 0f, 1f), vec3(((0.5f * _e1721.x) * (1f - _e1725.w))));
                                    }
                                }
                            }
                        }
                    }
                }
            } else {
                let _e1731 = kAllowOpaqueMats;
                let _e1732 = klass;
                if (_e1731 && (_e1732 == kCaliper)) {
                    {
                        let _e1735 = draw_tint;
                        let _e1737 = t0_;
                        let _e1739 = t0_;
                        base = mix(_e1735.xyz, _e1737.xyz, vec3(_e1739.w));
                        gloss = 0.65f;
                    }
                } else {
                    let _e1744 = kIsGlassAdd;
                    let _e1745 = kIsGlassBlend;
                    let _e1750 = klass;
                    if (((_e1744 || _e1745) || (kCarPassMode == 0i)) && (_e1750 == kGlass)) {
                        {
                            let _e1753 = kIsGlassAdd;
                            if _e1753 {
                                {
                                    let _e1754 = draw_tint;
                                    base = _e1754.xyz;
                                    gloss = 0.98f;
                                    alpha_2 = 1f;
                                }
                            } else {
                                let _e1758 = submat;
                                if (_e1758 == 6u) {
                                    {
                                        base = vec3<f32>(0.04f, 0.028f, 0.018f);
                                        reflectivity = 0.02f;
                                        gloss = 0.35f;
                                        let _e1767 = flags;
                                        if ((_e1767 & kFlagSlot1_) != 0u) {
                                            let _e1771 = t1_;
                                            local_81 = (_e1771.w * 0.18f);
                                        } else {
                                            local_81 = 0.025f;
                                        }
                                        let _e1777 = local_81;
                                        alpha_2 = _e1777;
                                        let _e1778 = alpha_2;
                                        if (_e1778 <= 0.005f) {
                                            discard;
                                        }
                                    }
                                } else {
                                    let _e1781 = flags;
                                    if ((_e1781 & kFlagCover) != 0u) {
                                        {
                                            let _e1785 = draw_tint;
                                            let _e1789 = draw_tint;
                                            is_red_1 = ((_e1785.x > 0.15f) && (_e1789.y < 0.05f));
                                            let _e1795 = draw_tint;
                                            let _e1799 = draw_tint;
                                            let _e1804 = draw_tint;
                                            is_amber_1 = (((_e1795.x > 0.35f) && (_e1799.y > 0.1f)) && (_e1804.z < 0.05f));
                                            let _e1810 = submat;
                                            if (_e1810 == 7u) {
                                                {
                                                    let _e1813 = flags;
                                                    let _e1817 = draw;
                                                    if (((_e1813 & kFlagSlot1_) != 0u) && (_e1817.params.w > 0.01f)) {
                                                        {
                                                            let _e1823 = draw;
                                                            opacity_1 = clamp(_e1823.params.w, 0f, 1f);
                                                            let _e1830 = t1_;
                                                            let _e1834 = opacity_1;
                                                            let _e1841 = clamp((_e1830.xyz * mix(1f, 0.16f, _e1834)), vec3(0.02f), vec3(1f));
                                                            out_color = vec4<f32>(_e1841.x, _e1841.y, _e1841.z, 1f);
                                                            return;
                                                        }
                                                    }
                                                    let _e1847 = flags;
                                                    if ((_e1847 & kFlagSlot1_) != 0u) {
                                                        let _e1853 = t1_;
                                                        local_82 = mix(vec3(1f), _e1853.xyz, vec3(0.25f));
                                                    } else {
                                                        local_82 = vec3(1f);
                                                    }
                                                    let _e1861 = local_82;
                                                    lens_tex_1 = _e1861;
                                                    let _e1863 = is_red_1;
                                                    if _e1863 {
                                                        local_84 = vec3<f32>(0.62f, 0.06f, 0.04f);
                                                    } else {
                                                        let _e1868 = is_amber_1;
                                                        if _e1868 {
                                                            local_83 = vec3<f32>(0.76f, 0.38f, 0.06f);
                                                        } else {
                                                            local_83 = vec3<f32>(0.88f, 0.9f, 0.93f);
                                                        }
                                                        let _e1878 = local_83;
                                                        local_84 = _e1878;
                                                    }
                                                    let _e1880 = local_84;
                                                    trans_1 = _e1880;
                                                    let _e1882 = trans_1;
                                                    let _e1883 = lens_tex_1;
                                                    trans_1 = clamp((_e1882 * _e1883), vec3(0.03f), vec3(1f));
                                                    let _e1890 = trans_1;
                                                    out_color = vec4<f32>(_e1890.x, _e1890.y, _e1890.z, 1f);
                                                    return;
                                                }
                                            }
                                            let _e1896 = draw_tint;
                                            base = _e1896.xyz;
                                            let _e1898 = is_red_1;
                                            if _e1898 {
                                                local_86 = 0.06f;
                                            } else {
                                                let _e1900 = is_amber_1;
                                                if _e1900 {
                                                    local_85 = 0.05f;
                                                } else {
                                                    local_85 = 0.08f;
                                                }
                                                let _e1904 = local_85;
                                                local_86 = _e1904;
                                            }
                                            let _e1906 = local_86;
                                            reflectivity = _e1906;
                                            gloss = 0.98f;
                                            let _e1908 = is_red_1;
                                            if _e1908 {
                                                local_88 = 0.65f;
                                            } else {
                                                let _e1910 = is_amber_1;
                                                if _e1910 {
                                                    local_87 = 0.45f;
                                                } else {
                                                    local_87 = 0.16f;
                                                }
                                                let _e1914 = local_87;
                                                local_88 = _e1914;
                                            }
                                            let _e1916 = local_88;
                                            alpha_2 = _e1916;
                                        }
                                    } else {
                                        {
                                            let _e1917 = submat;
                                            is_windshield = (_e1917 == 20u);
                                            let _e1921 = submat;
                                            is_instrument_glass = (_e1921 == 9u);
                                            let _e1925 = frame;
                                            let _e1930 = flags;
                                            cockpit_interior_glass = ((_e1925.shadow_bias.y > 0.5f) && ((_e1930 & kFlagInstanced) == 0u));
                                            let _e1936 = flags;
                                            if ((_e1936 & kFlagInstanced) == 0u) {
                                                let _e1940 = frame;
                                                local_89 = clamp(_e1940.paint_finish.w, 0f, 1f);
                                            } else {
                                                local_89 = 0f;
                                            }
                                            let _e1948 = local_89;
                                            raw_wtint = _e1948;
                                            let _e1950 = is_instrument_glass;
                                            if _e1950 {
                                                local_91 = 0f;
                                            } else {
                                                let _e1952 = is_windshield;
                                                if _e1952 {
                                                    let _e1953 = raw_wtint;
                                                    local_90 = (_e1953 * 0.15f);
                                                } else {
                                                    let _e1956 = raw_wtint;
                                                    local_90 = _e1956;
                                                }
                                                let _e1958 = local_90;
                                                local_91 = _e1958;
                                            }
                                            let _e1960 = local_91;
                                            wtint = _e1960;
                                            let _e1962 = cockpit_interior_glass;
                                            if _e1962 {
                                                {
                                                    let _e1963 = wtint;
                                                    wtint = (_e1963 * 0.25f);
                                                }
                                            }
                                            let _e1974 = wtint;
                                            base = mix(vec3<f32>(0f, 0.01f, 0.0072f), vec3<f32>(0.001f, 0.003f, 0.0025f), vec3(_e1974));
                                            let _e1977 = cockpit_interior_glass;
                                            if _e1977 {
                                                local_92 = 0.018f;
                                            } else {
                                                local_92 = 0.047f;
                                            }
                                            let _e1981 = local_92;
                                            reflectivity = _e1981;
                                            gloss = 0.97f;
                                            let _e1983 = is_instrument_glass;
                                            if _e1983 {
                                                local_94 = 0.1f;
                                            } else {
                                                let _e1985 = is_windshield;
                                                if _e1985 {
                                                    let _e1988 = raw_wtint;
                                                    local_93 = mix(0.18f, 0.28f, _e1988);
                                                } else {
                                                    let _e1992 = wtint;
                                                    local_93 = mix(0.48f, 0.9f, _e1992);
                                                }
                                                let _e1995 = local_93;
                                                local_94 = _e1995;
                                            }
                                            let _e1997 = local_94;
                                            alpha_2 = _e1997;
                                            let _e1998 = is_instrument_glass;
                                            let _e2000 = cockpit_interior_glass;
                                            if (!(_e1998) && !(_e2000)) {
                                                {
                                                    let _e2003 = alpha_2;
                                                    let _e2004 = frame;
                                                    alpha_2 = clamp((_e2003 * clamp(_e2004.mat_car_scales.z, 0.5f, 1.6f)), 0.12f, 0.92f);
                                                }
                                            }
                                            let _e2014 = cockpit_interior_glass;
                                            if _e2014 {
                                                {
                                                    let _e2015 = alpha_2;
                                                    let _e2016 = is_windshield;
                                                    if _e2016 {
                                                        local_95 = 0.35f;
                                                    } else {
                                                        local_95 = 0.45f;
                                                    }
                                                    let _e2020 = local_95;
                                                    alpha_2 = (_e2015 * _e2020);
                                                }
                                            }
                                            let _e2022 = flags;
                                            if ((_e2022 & kFlagLampEmissive) != 0u) {
                                                {
                                                    let _e2026 = draw_tint;
                                                    emissive = _e2026.xyz;
                                                }
                                            }
                                            let _e2028 = flags;
                                            let _e2032 = submat;
                                            if (((_e2028 & kFlagInstanced) == 0u) && (_e2032 != 9u)) {
                                                {
                                                    let _e2038 = submat;
                                                    if (_e2038 == 20u) {
                                                        {
                                                            let _e2041 = frame;
                                                            let _e2046 = frame;
                                                            win_dmg = max(_e2041.damage_dirt.z, smoothstep(0.25f, 0.92f, _e2046.damage_zones.x));
                                                        }
                                                    } else {
                                                        let _e2051 = submat;
                                                        if (_e2051 == 21u) {
                                                            {
                                                                let _e2056 = frame;
                                                                win_dmg = smoothstep(0.22f, 0.92f, _e2056.damage_zones.y);
                                                            }
                                                        } else {
                                                            let _e2060 = submat;
                                                            if (_e2060 == 22u) {
                                                                {
                                                                    let _e2065 = frame;
                                                                    win_dmg = smoothstep(0.22f, 0.92f, _e2065.damage_zones.z);
                                                                }
                                                            } else {
                                                                let _e2069 = submat;
                                                                if (_e2069 == 23u) {
                                                                    {
                                                                        let _e2074 = frame;
                                                                        win_dmg = smoothstep(0.22f, 0.92f, _e2074.damage_zones.w);
                                                                    }
                                                                } else {
                                                                    let _e2078 = v_uv0_1;
                                                                    if (_e2078.x < 0.5f) {
                                                                        {
                                                                            let _e2082 = frame;
                                                                            let _e2087 = frame;
                                                                            win_dmg = max(_e2082.damage_dirt.z, smoothstep(0.25f, 0.92f, _e2087.damage_zones.x));
                                                                        }
                                                                    } else {
                                                                        let _e2092 = v_local_pos_1;
                                                                        let _e2096 = v_local_pos_1;
                                                                        if ((_e2092.z > 0.55f) && (abs(_e2096.x) < 0.65f)) {
                                                                            {
                                                                                let _e2104 = frame;
                                                                                win_dmg = smoothstep(0.22f, 0.92f, _e2104.damage_zones.y);
                                                                            }
                                                                        } else {
                                                                            let _e2108 = v_local_pos_1;
                                                                            if (_e2108.x < -0.4f) {
                                                                                {
                                                                                    let _e2115 = frame;
                                                                                    win_dmg = smoothstep(0.22f, 0.92f, _e2115.damage_zones.z);
                                                                                }
                                                                            } else {
                                                                                let _e2119 = v_local_pos_1;
                                                                                if (_e2119.x > 0.4f) {
                                                                                    {
                                                                                        let _e2125 = frame;
                                                                                        win_dmg = smoothstep(0.22f, 0.92f, _e2125.damage_zones.w);
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                    let _e2129 = win_dmg;
                                                    if (_e2129 > 0.04f) {
                                                        {
                                                            let _e2132 = v_uv0_1;
                                                            guv = clamp(_e2132, vec2(0.002f), vec2(0.998f));
                                                            let _e2139 = guv;
                                                            let _e2140 = textureSample(shared_glass_crack_tex, shared_glass_crack_smp, _e2139);
                                                            gt = _e2140;
                                                            let _e2142 = submat;
                                                            let _e2145 = submat;
                                                            let _e2149 = submat;
                                                            let _e2153 = guv;
                                                            tempered = ((((_e2142 == 21u) || (_e2145 == 22u)) || (_e2149 == 23u)) || (_e2153.x >= 0.5f));
                                                            let _e2159 = tempered;
                                                            let _e2160 = win_dmg;
                                                            let _e2164 = gt;
                                                            if ((_e2159 && (_e2160 > 0.72f)) && (_e2164.w < 0.5f)) {
                                                                {
                                                                    discard;
                                                                }
                                                            }
                                                            let _e2169 = gt;
                                                            let _e2171 = gt;
                                                            let _e2173 = gt;
                                                            crack_rgb = max(_e2169.x, max(_e2171.y, _e2173.z));
                                                            let _e2178 = tempered;
                                                            let _e2179 = win_dmg;
                                                            if (_e2178 && (_e2179 <= 0.72f)) {
                                                                {
                                                                    let _e2183 = guv;
                                                                    let _e2194 = guv;
                                                                    spider_uv = vec2<f32>(clamp((((_e2183.x - 0.5f) * 0.96f) + 0.02f), 0.004f, 0.496f), _e2194.y);
                                                                    let _e2198 = spider_uv;
                                                                    let _e2199 = textureSample(shared_glass_crack_tex, shared_glass_crack_smp, _e2198);
                                                                    sp = _e2199.xyz;
                                                                    let _e2202 = crack_rgb;
                                                                    let _e2203 = sp;
                                                                    let _e2205 = sp;
                                                                    let _e2207 = sp;
                                                                    crack_rgb = max(_e2202, max(_e2203.x, max(_e2205.y, _e2207.z)));
                                                                }
                                                            }
                                                            let _e2214 = win_dmg;
                                                            dmg_vis = smoothstep(0.04f, 0.85f, _e2214);
                                                            let _e2219 = dmg_vis;
                                                            let _e2222 = crack_rgb;
                                                            let _e2224 = dmg_vis;
                                                            vein = (smoothstep(mix(0.3f, 0.08f, _e2219), 0.6f, _e2222) * _e2224);
                                                            let _e2227 = vein;
                                                            glass_crack_vein = _e2227;
                                                            let _e2228 = base;
                                                            let _e2233 = vein;
                                                            base = mix(_e2228, vec3<f32>(0.46f, 0.54f, 0.52f), vec3((_e2233 * 0.7f)));
                                                            let _e2238 = alpha_2;
                                                            let _e2239 = vein;
                                                            alpha_2 = clamp((_e2238 + (_e2239 * 0.36f)), 0f, 0.88f);
                                                            let _e2246 = gloss;
                                                            let _e2248 = vein;
                                                            gloss = mix(_e2246, 0.3f, _e2248);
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
                        let _e2250 = kAllowOpaqueMats;
                        let _e2251 = klass;
                        if (_e2250 && (_e2251 == kLamp)) {
                            {
                                let _e2254 = flags;
                                if ((_e2254 & kFlagSlot1_) != 0u) {
                                    let _e2258 = t1_;
                                    local_96 = _e2258.xyz;
                                } else {
                                    let _e2260 = t0_;
                                    local_96 = _e2260.xyz;
                                }
                                let _e2263 = local_96;
                                base = _e2263;
                                let _e2264 = flags;
                                lamp_emissive = ((_e2264 & kFlagLampEmissive) != 0u);
                                let _e2269 = lamp_emissive;
                                if _e2269 {
                                    local_97 = 0.3f;
                                } else {
                                    local_97 = 0.14f;
                                }
                                let _e2273 = local_97;
                                reflectivity = _e2273;
                                let _e2274 = lamp_emissive;
                                if _e2274 {
                                    local_98 = 0.85f;
                                } else {
                                    local_98 = 0.62f;
                                }
                                let _e2278 = local_98;
                                gloss = _e2278;
                                let _e2279 = lamp_emissive;
                                if _e2279 {
                                    local_99 = 0.5f;
                                } else {
                                    local_99 = 0.35f;
                                }
                                let _e2283 = local_99;
                                metal = _e2283;
                                let _e2284 = lamp_emissive;
                                if !(_e2284) {
                                    {
                                        let _e2286 = base;
                                        base = (_e2286 * 0.28f);
                                    }
                                }
                                let _e2291 = kIsInstPass;
                                let _e2293 = flags;
                                if (!(_e2291) && ((_e2293 & kFlagInstanced) == 0u)) {
                                    {
                                        let _e2298 = v_local_pos_1;
                                        is_front = (_e2298.z < 0f);
                                        let _e2303 = v_local_pos_1;
                                        is_left = (_e2303.x < 0f);
                                        let _e2308 = is_front;
                                        if _e2308 {
                                            let _e2309 = is_left;
                                            if _e2309 {
                                                let _e2310 = frame;
                                                local_100 = _e2310.damage_corners.x;
                                            } else {
                                                let _e2313 = frame;
                                                local_100 = _e2313.damage_corners.y;
                                            }
                                            let _e2317 = local_100;
                                            local_102 = _e2317;
                                        } else {
                                            let _e2318 = is_left;
                                            if _e2318 {
                                                let _e2319 = frame;
                                                local_101 = _e2319.damage_corners.z;
                                            } else {
                                                let _e2322 = frame;
                                                local_101 = _e2322.damage_corners.w;
                                            }
                                            let _e2326 = local_101;
                                            local_102 = _e2326;
                                        }
                                        let _e2328 = local_102;
                                        corner_dmg = _e2328;
                                        let _e2330 = corner_dmg;
                                        let _e2333 = frame;
                                        if ((_e2330 <= 0.001f) && (_e2333.damage_dirt.w > 0.01f)) {
                                            {
                                                let _e2341 = v_local_pos_1;
                                                let _e2345 = frame;
                                                lf = (smoothstep(0.55f, 1.75f, -(_e2341.z)) * _e2345.damage_zones.x);
                                                let _e2352 = v_local_pos_1;
                                                let _e2355 = frame;
                                                lr = (smoothstep(0.55f, 1.75f, _e2352.z) * _e2355.damage_zones.y);
                                                let _e2362 = v_local_pos_1;
                                                let _e2366 = frame;
                                                ll = (smoothstep(0.35f, 0.88f, -(_e2362.x)) * _e2366.damage_zones.z);
                                                let _e2373 = v_local_pos_1;
                                                let _e2376 = frame;
                                                lri = (smoothstep(0.35f, 0.88f, _e2373.x) * _e2376.damage_zones.w);
                                                let _e2381 = lf;
                                                let _e2382 = lr;
                                                let _e2386 = ll;
                                                let _e2387 = lri;
                                                let _e2395 = frame;
                                                corner_dmg = (clamp(((max(_e2381, _e2382) * 0.72f) + (max(_e2386, _e2387) * 0.35f)), 0f, 1f) * _e2395.damage_dirt.w);
                                            }
                                        }
                                        let _e2399 = corner_dmg;
                                        if (_e2399 >= 0.45f) {
                                            {
                                                let _e2404 = corner_dmg;
                                                shatter = smoothstep(0.45f, 0.78f, _e2404);
                                                lamp_alive = 0f;
                                                let _e2408 = base;
                                                let _e2411 = shatter;
                                                base = (_e2408 * mix(0.55f, 0.25f, _e2411));
                                                let _e2414 = gloss;
                                                let _e2417 = shatter;
                                                gloss = (_e2414 * mix(0.45f, 0.18f, _e2417));
                                            }
                                        } else {
                                            let _e2420 = corner_dmg;
                                            if (_e2420 > 0.22f) {
                                                {
                                                    let _e2427 = corner_dmg;
                                                    lamp_alive = mix(1f, 0.65f, smoothstep(0.22f, 0.45f, _e2427));
                                                }
                                            }
                                        }
                                    }
                                }
                                let _e2430 = flags;
                                if ((_e2430 & kFlagLampEmissive) != 0u) {
                                    {
                                        let _e2434 = base;
                                        let _e2436 = base;
                                        let _e2438 = base;
                                        peak = max(_e2434.x, max(_e2436.y, _e2438.z));
                                        let _e2447 = peak;
                                        lens_detail = mix(0.65f, 1.3f, smoothstep(0.02f, 0.6f, _e2447));
                                        let _e2453 = nv;
                                        ang = (0.65f + (0.35f * pow(_e2453, 0.85f)));
                                        let _e2461 = frame;
                                        lamp_hdr_gain = mix(1.85f, 3.15f, clamp(_e2461.sky_color.w, 0f, 1f));
                                        let _e2469 = draw_tint;
                                        let _e2471 = lens_detail;
                                        let _e2473 = ang;
                                        if kLinearOut {
                                            let _e2475 = lamp_hdr_gain;
                                            local_103 = _e2475;
                                        } else {
                                            local_103 = 0.95f;
                                        }
                                        let _e2478 = local_103;
                                        let _e2480 = lamp_alive;
                                        emissive = ((((_e2469.xyz * _e2471) * _e2473) * _e2478) * _e2480);
                                    }
                                }
                            }
                        } else {
                            let _e2482 = kAllowOpaqueMats;
                            let _e2483 = klass;
                            let _e2485 = kAllowFullSpecial;
                            let _e2486 = klass;
                            if (_e2482 && ((_e2483 == kInterior) || (_e2485 && (_e2486 == kGauge)))) {
                                {
                                    let _e2491 = flags;
                                    let _e2495 = flags;
                                    let _e2500 = t1_;
                                    if ((((_e2491 & kFlagCutout) != 0u) && ((_e2495 & kFlagSlot1_) != 0u)) && (_e2500.w < 0.5f)) {
                                        discard;
                                    }
                                    let _e2505 = flags;
                                    if ((_e2505 & kFlagSlot1_) != 0u) {
                                        let _e2509 = t1_;
                                        local_104 = _e2509.xyz;
                                    } else {
                                        let _e2511 = t0_;
                                        local_104 = _e2511.xyz;
                                    }
                                    let _e2514 = local_104;
                                    base = _e2514;
                                    let _e2515 = frame;
                                    head_amt = clamp(_e2515.cockpit_mfd_ext.w, 0f, 1f);
                                    let _e2522 = frame;
                                    gauge_scale = clamp((_e2522.paint_shader_d.w / 3f), 0f, 3f);
                                    let _e2533 = frame;
                                    let _e2536 = frame;
                                    gauge_night_atten = mix(1f, 0.12f, clamp(max(_e2533.sky_color.w, _e2536.ground_color.w), 0f, 1f));
                                    let _e2545 = kAllowFullSpecial;
                                    let _e2546 = submat;
                                    if (_e2545 && (_e2546 == 15u)) {
                                        {
                                            let _e2554 = base;
                                            base = mix(vec3<f32>(0.78f, 0.12f, 0.025f), _e2554, vec3(0.25f));
                                            let _e2558 = flags;
                                            if ((_e2558 & kFlagLampEmissive) != 0u) {
                                                let _e2562 = draw_tint;
                                                let _e2564 = draw_tint;
                                                let _e2566 = draw_tint;
                                                local_105 = (max(_e2562.x, max(_e2564.y, _e2566.z)) * 0.35f);
                                            } else {
                                                let _e2572 = head_amt;
                                                let _e2573 = gauge_scale;
                                                local_105 = (_e2572 * _e2573);
                                            }
                                            let _e2576 = local_105;
                                            needle_emit = _e2576;
                                            let _e2582 = needle_emit;
                                            if kLinearOut {
                                                local_106 = 0.85f;
                                            } else {
                                                local_106 = 0.65f;
                                            }
                                            let _e2587 = local_106;
                                            let _e2589 = gauge_night_atten;
                                            emissive = (((vec3<f32>(0.95f, 0.18f, 0.04f) * _e2582) * _e2587) * _e2589);
                                            gloss = 0.35f;
                                        }
                                    } else {
                                        let _e2592 = kAllowFullSpecial;
                                        let _e2593 = submat;
                                        if (_e2592 && (_e2593 == 16u)) {
                                            {
                                                let _e2597 = draw;
                                                let _e2602 = draw;
                                                if ((_e2597.uv1_.y > 0.01f) && (_e2602.uv1_.w > 0.01f)) {
                                                    let _e2608 = v_local_pos_1;
                                                    let _e2610 = draw;
                                                    let _e2614 = draw;
                                                    local_107 = clamp(((_e2608.xy - _e2610.uv1_.xz) * _e2614.uv1_.yw), vec2(0f), vec2(1f));
                                                } else {
                                                    let _e2623 = v_uv0_1;
                                                    local_107 = clamp(_e2623, vec2(0f), vec2(1f));
                                                }
                                                let _e2630 = local_107;
                                                muv_2 = _e2630;
                                                let _e2632 = muv_2;
                                                let _e2633 = eval_cockpit_mfd(_e2632);
                                                mfd_lit = _e2633;
                                                let _e2639 = mfd_lit;
                                                base = (vec3<f32>(0.015f, 0.022f, 0.032f) + (_e2639 * 0.15f));
                                                if kLinearOut {
                                                    local_108 = 0.72f;
                                                } else {
                                                    local_108 = 0.65f;
                                                }
                                                let _e2646 = local_108;
                                                let _e2647 = gauge_night_atten;
                                                mfd_gain = (_e2646 * _e2647);
                                                let _e2650 = mfd_lit;
                                                let _e2651 = mfd_gain;
                                                emissive = (_e2650 * _e2651);
                                                gloss = 0.88f;
                                                reflectivity = 0.06f;
                                            }
                                        } else {
                                            let _e2655 = kAllowFullSpecial;
                                            let _e2656 = submat;
                                            if (_e2655 && (_e2656 == 17u)) {
                                                {
                                                    let _e2660 = flags;
                                                    if ((_e2660 & kFlagNoSlot0_) == 0u) {
                                                        let _e2664 = t0_;
                                                        local_109 = (_e2664.xyz * 0.35f);
                                                    } else {
                                                        local_109 = vec3<f32>(0.015f, 0.016f, 0.018f);
                                                    }
                                                    let _e2673 = local_109;
                                                    dial_bg = _e2673;
                                                    let _e2675 = flags;
                                                    if ((_e2675 & kFlagSlot1_) != 0u) {
                                                        let _e2679 = t1_;
                                                        local_110 = _e2679.xyz;
                                                    } else {
                                                        local_110 = vec3(0f);
                                                    }
                                                    let _e2684 = local_110;
                                                    mark = _e2684;
                                                    let _e2686 = dial_bg;
                                                    let _e2687 = mark;
                                                    base = max(_e2686, (_e2687 * 0.58f));
                                                    let _e2691 = flags;
                                                    if ((_e2691 & kFlagLampEmissive) != 0u) {
                                                        let _e2695 = draw_tint;
                                                        let _e2697 = draw_tint;
                                                        let _e2699 = draw_tint;
                                                        local_111 = (max(_e2695.x, max(_e2697.y, _e2699.z)) * 0.38f);
                                                    } else {
                                                        let _e2705 = head_amt;
                                                        let _e2706 = gauge_scale;
                                                        local_111 = (_e2705 * _e2706);
                                                    }
                                                    let _e2709 = local_111;
                                                    dial_emit = _e2709;
                                                    let _e2711 = mark;
                                                    let _e2712 = dial_emit;
                                                    if kLinearOut {
                                                        local_112 = 1.15f;
                                                    } else {
                                                        local_112 = 0.9f;
                                                    }
                                                    let _e2717 = local_112;
                                                    let _e2719 = gauge_night_atten;
                                                    emissive = (((_e2711 * _e2712) * _e2717) * _e2719);
                                                    gloss = 0.32f;
                                                }
                                            } else {
                                                let _e2722 = kAllowFullSpecial;
                                                let _e2724 = klass;
                                                if (!(_e2722) || (_e2724 == kInterior)) {
                                                    {
                                                        let _e2727 = flags;
                                                        if ((_e2727 & kFlagSlot1_) != 0u) {
                                                            {
                                                                let _e2731 = t1_;
                                                                let _e2733 = draw_tint;
                                                                base = (_e2731.xyz * _e2733.xyz);
                                                            }
                                                        } else {
                                                            {
                                                                let _e2736 = submat;
                                                                if (_e2736 == 5u) {
                                                                    local_113 = vec3<f32>(0.24f, 0.25f, 0.27f);
                                                                } else {
                                                                    local_113 = vec3<f32>(0.045f, 0.048f, 0.052f);
                                                                }
                                                                let _e2748 = local_113;
                                                                fallback_col = _e2748;
                                                                let _e2750 = fallback_col;
                                                                let _e2751 = draw_tint;
                                                                base = (_e2750 * _e2751.xyz);
                                                            }
                                                        }
                                                        let _e2754 = submat;
                                                        if (_e2754 == 5u) {
                                                            {
                                                                metal = 0.35f;
                                                                gloss = 0.4f;
                                                                reflectivity = 0.08f;
                                                            }
                                                        } else {
                                                            let _e2760 = submat;
                                                            if (_e2760 == 19u) {
                                                                {
                                                                    gloss = 0.62f;
                                                                    reflectivity = 0.05f;
                                                                }
                                                            } else {
                                                                let _e2765 = submat;
                                                                if (_e2765 == 23u) {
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
                                                        let _e2772 = flags;
                                                        if ((_e2772 & kFlagSlot1_) != 0u) {
                                                            {
                                                                let _e2778 = t1_;
                                                                surround_a = smoothstep(0.15f, 0.55f, _e2778.w);
                                                                let _e2784 = t1_;
                                                                let _e2786 = t1_;
                                                                let _e2794 = t1_;
                                                                let _e2800 = t1_;
                                                                mint_excess = ((smoothstep(0.04f, 0.16f, (_e2784.y - (_e2786.x * 1.08f))) * smoothstep(0.12f, 0.26f, _e2794.y)) * smoothstep(0.08f, 0.22f, _e2800.z));
                                                                let _e2805 = surround_a;
                                                                let _e2807 = mint_excess;
                                                                keep_dial = (_e2805 * (1f - (_e2807 * 0.94f)));
                                                                let _e2817 = base;
                                                                let _e2818 = keep_dial;
                                                                base = mix(vec3<f32>(0.01f, 0.012f, 0.014f), _e2817, vec3(_e2818));
                                                                let _e2821 = flags;
                                                                if ((_e2821 & kFlagLampEmissive) != 0u) {
                                                                    {
                                                                        let _e2825 = base;
                                                                        let _e2826 = draw_tint;
                                                                        let _e2829 = keep_dial;
                                                                        let _e2831 = gauge_night_atten;
                                                                        emissive = (((_e2825 * _e2826.xyz) * _e2829) * _e2831);
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            let _e2833 = flags;
                                                            if ((_e2833 & kFlagLampEmissive) != 0u) {
                                                                {
                                                                    let _e2837 = base;
                                                                    let _e2838 = draw_tint;
                                                                    let _e2841 = gauge_night_atten;
                                                                    emissive = ((_e2837 * _e2838.xyz) * _e2841);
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
                                let _e2844 = kAllowOpaqueMats;
                                let _e2845 = klass;
                                if (_e2844 && (_e2845 == kTyre)) {
                                    {
                                        let _e2848 = flags;
                                        if ((_e2848 & kFlagSlot1_) != 0u) {
                                            let _e2852 = t1_;
                                            local_114 = _e2852.xyz;
                                        } else {
                                            local_114 = vec3(0.035f);
                                        }
                                        let _e2857 = local_114;
                                        base = _e2857;
                                        let _e2860 = kIsInstPass;
                                        let _e2862 = flags;
                                        if (!(_e2860) && ((_e2862 & kFlagInstanced) == 0u)) {
                                            {
                                                let _e2867 = frame;
                                                tyre_dirt_amt = _e2867.damage_dirt.y;
                                            }
                                        } else {
                                            let _e2870 = kIsInstPass;
                                            let _e2871 = flags;
                                            if (_e2870 || ((_e2871 & kFlagInstanced) != 0u)) {
                                                {
                                                    let _e2876 = v_instance_1;
                                                    let _e2878 = global.car_instances[_e2876];
                                                    td_bits = u32(round(max(_e2878.pad.w, 0f)));
                                                    let _e2886 = td_bits;
                                                    tyre_dirt_amt = (f32(((_e2886 >> 8u) & 255u)) * 0.003921569f);
                                                }
                                            }
                                        }
                                        let _e2896 = tyre_dirt_amt;
                                        if (_e2896 > 0.01f) {
                                            {
                                                let _e2899 = kIsPlayerDrive;
                                                let _e2900 = kIsInstPass;
                                                if (_e2899 || _e2900) {
                                                    let _e2904 = v_local_pos_1;
                                                    let _e2908 = v_local_pos_1;
                                                    let _e2915 = v_local_pos_1;
                                                    local_115 = (0.5f + ((0.5f * sin(((_e2904.y * 34f) + (_e2908.z * 29f)))) * cos((_e2915.x * 23f))));
                                                } else {
                                                    let _e2922 = v_local_pos_1;
                                                    let _e2926 = v_local_pos_1;
                                                    let _e2930 = v_local_pos_1;
                                                    let _e2937 = fbm(((_e2922.yz * 18f) + vec2<f32>((_e2926.x * 14f), (-(_e2930.x) * 11f))));
                                                    local_115 = _e2937;
                                                }
                                                let _e2939 = local_115;
                                                mud_n = _e2939;
                                                let _e2941 = tyre_dirt_amt;
                                                let _e2944 = mud_n;
                                                mud = clamp((_e2941 * (0.55f + (0.65f * _e2944))), 0f, 0.88f);
                                                let _e2952 = base;
                                                let _e2957 = mud;
                                                base = mix(_e2952, vec3<f32>(0.16f, 0.11f, 0.065f), vec3(_e2957));
                                            }
                                        }
                                        reflectivity = 0.035f;
                                        gloss = 0.18f;
                                    }
                                } else {
                                    let _e2962 = kAllowOpaqueMats;
                                    let _e2963 = kIsGlassBlend;
                                    let _e2965 = klass;
                                    if ((_e2962 || _e2963) && (_e2965 == kRim)) {
                                        {
                                            let _e2968 = submat;
                                            if (_e2968 == 1u) {
                                                local_120 = vec3<f32>(0.76f, 0.78f, 0.82f);
                                            } else {
                                                let _e2975 = submat;
                                                if (_e2975 == 2u) {
                                                    local_119 = vec3<f32>(0.055f, 0.06f, 0.065f);
                                                } else {
                                                    let _e2982 = submat;
                                                    let _e2985 = submat;
                                                    if ((_e2982 == 3u) || (_e2985 == 13u)) {
                                                        local_118 = vec3<f32>(0.36f, 0.37f, 0.39f);
                                                    } else {
                                                        let _e2993 = submat;
                                                        if (_e2993 == 14u) {
                                                            local_117 = vec3<f32>(0.14f, 0.145f, 0.155f);
                                                        } else {
                                                            let _e3000 = submat;
                                                            if (_e3000 == 4u) {
                                                                local_116 = vec3<f32>(0.46f, 0.48f, 0.52f);
                                                            } else {
                                                                local_116 = vec3<f32>(0.56f, 0.58f, 0.62f);
                                                            }
                                                            let _e3012 = local_116;
                                                            local_117 = _e3012;
                                                        }
                                                        let _e3014 = local_117;
                                                        local_118 = _e3014;
                                                    }
                                                    let _e3016 = local_118;
                                                    local_119 = _e3016;
                                                }
                                                let _e3018 = local_119;
                                                local_120 = _e3018;
                                            }
                                            let _e3020 = local_120;
                                            rim_default = _e3020;
                                            let _e3022 = kIsInstPass;
                                            let _e3024 = frame;
                                            let _e3030 = flags;
                                            if ((!(_e3022) && (_e3024.rim_shader.w > 0.5f)) && ((_e3030 & kFlagInstanced) == 0u)) {
                                                let _e3035 = frame;
                                                local_121 = _e3035.rim_tint_dirt.xyz;
                                            } else {
                                                local_121 = vec3(1f);
                                            }
                                            let _e3041 = local_121;
                                            rim_xml_tint = _e3041;
                                            let _e3043 = submat;
                                            let _e3046 = submat;
                                            let _e3050 = submat;
                                            let _e3054 = submat;
                                            is_brake_or_hub = ((((_e3043 == 3u) || (_e3046 == 4u)) || (_e3050 == 13u)) || (_e3054 == 14u));
                                            let _e3059 = is_brake_or_hub;
                                            let _e3061 = submat;
                                            let _e3065 = flags;
                                            is_rim_painted = ((!(_e3059) && (_e3061 != 2u)) && ((_e3065 & kFlagRimPaint) != 0u));
                                            let _e3071 = is_rim_painted;
                                            if _e3071 {
                                                let _e3072 = draw_tint;
                                                let _e3074 = rim_xml_tint;
                                                local_122 = (_e3072.xyz * _e3074);
                                            } else {
                                                let _e3076 = rim_default;
                                                local_122 = _e3076;
                                            }
                                            let _e3078 = local_122;
                                            rim_paint = _e3078;
                                            let _e3080 = draw;
                                            wblur = clamp(_e3080.params.w, 0f, 1f);
                                            let _e3087 = flags;
                                            if ((_e3087 & kFlagBlurRim) != 0u) {
                                                {
                                                    let _e3093 = wblur;
                                                    let _e3095 = draw_tint;
                                                    blur_vis = (smoothstep(0.05f, 0.55f, _e3093) * clamp(_e3095.w, 0f, 1f));
                                                    let _e3102 = blur_vis;
                                                    if (_e3102 <= 0.004f) {
                                                        discard;
                                                    }
                                                    let _e3105 = flags;
                                                    if ((_e3105 & kFlagSlot1_) != 0u) {
                                                        let _e3109 = t1_;
                                                        local_123 = _e3109;
                                                    } else {
                                                        let _e3110 = t0_;
                                                        local_123 = _e3110;
                                                    }
                                                    let _e3112 = local_123;
                                                    btex = _e3112;
                                                    let _e3114 = is_rim_painted;
                                                    if _e3114 {
                                                        {
                                                            let _e3115 = btex;
                                                            bluma = clamp(((dot(_e3115.xyz, vec3<f32>(0.2126f, 0.7152f, 0.0722f)) * 1.45f) + 0.12f), 0.2f, 1.15f);
                                                            let _e3130 = rim_paint;
                                                            let _e3131 = bluma;
                                                            let _e3133 = btex;
                                                            let _e3135 = rim_xml_tint;
                                                            base = mix((_e3130 * _e3131), (_e3133.xyz * _e3135), vec3(0.15f));
                                                        }
                                                    } else {
                                                        {
                                                            let _e3140 = btex;
                                                            let _e3142 = rim_xml_tint;
                                                            base = (_e3140.xyz * _e3142);
                                                        }
                                                    }
                                                    let _e3144 = btex;
                                                    let _e3146 = blur_vis;
                                                    alpha_2 = clamp((_e3144.w * _e3146), 0f, 1f);
                                                    let _e3151 = alpha_2;
                                                    if (_e3151 <= 0.01f) {
                                                        discard;
                                                    }
                                                }
                                            } else {
                                                let _e3154 = kAllowOpaqueMats;
                                                let _e3155 = kIsGlassBlend;
                                                if (_e3154 || _e3155) {
                                                    {
                                                        let _e3157 = flags;
                                                        if ((_e3157 & kFlagNoSlot0_) == 0u) {
                                                            {
                                                                let _e3161 = is_brake_or_hub;
                                                                if _e3161 {
                                                                    {
                                                                        let _e3162 = rim_default;
                                                                        let _e3163 = t0_;
                                                                        let _e3165 = t0_;
                                                                        base = mix(_e3162, _e3163.xyz, vec3(_e3165.w));
                                                                    }
                                                                } else {
                                                                    let _e3169 = is_rim_painted;
                                                                    if _e3169 {
                                                                        {
                                                                            let _e3170 = t0_;
                                                                            luma_ao = clamp(((dot(_e3170.xyz, vec3<f32>(0.2126f, 0.7152f, 0.0722f)) * 1.45f) + 0.12f), 0.2f, 1.15f);
                                                                            let _e3185 = rim_paint;
                                                                            let _e3186 = luma_ao;
                                                                            let _e3188 = t0_;
                                                                            let _e3190 = t0_;
                                                                            base = mix((_e3185 * _e3186), _e3188.xyz, vec3(_e3190.w));
                                                                        }
                                                                    } else {
                                                                        {
                                                                            let _e3194 = t0_;
                                                                            let _e3196 = rim_xml_tint;
                                                                            base = (_e3194.xyz * _e3196);
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e3198 = rim_paint;
                                                                base = _e3198;
                                                            }
                                                        }
                                                        let _e3199 = kIsGlassBlend;
                                                        let _e3200 = flags;
                                                        let _e3205 = wblur;
                                                        if ((_e3199 && ((_e3200 & kFlagHasBlurMesh) != 0u)) && (_e3205 > 0.35f)) {
                                                            {
                                                                let _e3212 = wblur;
                                                                alpha_2 = clamp((1f - smoothstep(0.35f, 0.85f, _e3212)), 0f, 1f);
                                                                is_fading_spoke = true;
                                                            }
                                                        }
                                                        let _e3219 = kAllowOpaqueMats;
                                                        let _e3222 = kIsInstPass;
                                                        let _e3225 = flags;
                                                        let _e3230 = wblur;
                                                        let _e3234 = flags;
                                                        if (((((_e3219 && !(kMobileFast)) && !(_e3222)) && ((_e3225 & kFlagHasBlurMesh) == 0u)) && (_e3230 > 0.01f)) && ((_e3234 & kFlagNoSlot0_) == 0u)) {
                                                            {
                                                                let _e3239 = v_uv0_1;
                                                                duv_1 = (_e3239 - vec2(0.5f));
                                                                let _e3244 = base;
                                                                acc = _e3244;
                                                                let _e3246 = wblur;
                                                                span = (_e3246 * 0.52f);
                                                                loop {
                                                                    let _e3253 = k_1;
                                                                    if !((_e3253 <= 3i)) {
                                                                        break;
                                                                    }
                                                                    {
                                                                        let _e3260 = k_1;
                                                                        if (_e3260 == 0i) {
                                                                            continue;
                                                                        }
                                                                        let _e3263 = k_1;
                                                                        let _e3265 = span;
                                                                        a_3 = (f32(_e3263) * (_e3265 / 3f));
                                                                        let _e3270 = a_3;
                                                                        ca = cos(_e3270);
                                                                        let _e3273 = a_3;
                                                                        sa = sin(_e3273);
                                                                        let _e3278 = ca;
                                                                        let _e3279 = duv_1;
                                                                        let _e3282 = sa;
                                                                        let _e3283 = duv_1;
                                                                        let _e3287 = sa;
                                                                        let _e3288 = duv_1;
                                                                        let _e3291 = ca;
                                                                        let _e3292 = duv_1;
                                                                        ruv = (vec2(0.5f) + vec2<f32>(((_e3278 * _e3279.x) - (_e3282 * _e3283.y)), ((_e3287 * _e3288.x) + (_e3291 * _e3292.y))));
                                                                        let _e3299 = ruv;
                                                                        let _e3300 = textureSample(slot0_tex, slot0_smp, _e3299);
                                                                        s0_1 = _e3300;
                                                                        let _e3302 = is_brake_or_hub;
                                                                        if _e3302 {
                                                                            {
                                                                                let _e3303 = acc;
                                                                                let _e3304 = rim_default;
                                                                                let _e3305 = s0_1;
                                                                                let _e3307 = s0_1;
                                                                                acc = (_e3303 + mix(_e3304, _e3305.xyz, vec3(_e3307.w)));
                                                                            }
                                                                        } else {
                                                                            let _e3312 = is_rim_painted;
                                                                            if _e3312 {
                                                                                {
                                                                                    let _e3313 = s0_1;
                                                                                    sluma = clamp(((dot(_e3313.xyz, vec3<f32>(0.2126f, 0.7152f, 0.0722f)) * 1.45f) + 0.12f), 0.2f, 1.15f);
                                                                                    let _e3328 = acc;
                                                                                    let _e3329 = rim_paint;
                                                                                    let _e3330 = sluma;
                                                                                    let _e3332 = s0_1;
                                                                                    let _e3334 = s0_1;
                                                                                    acc = (_e3328 + mix((_e3329 * _e3330), _e3332.xyz, vec3(_e3334.w)));
                                                                                }
                                                                            } else {
                                                                                {
                                                                                    let _e3339 = acc;
                                                                                    let _e3340 = s0_1;
                                                                                    let _e3342 = rim_xml_tint;
                                                                                    acc = (_e3339 + (_e3340.xyz * _e3342));
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                    continuing {
                                                                        let _e3257 = k_1;
                                                                        k_1 = (_e3257 + 1i);
                                                                    }
                                                                }
                                                                let _e3345 = base;
                                                                let _e3346 = acc;
                                                                let _e3350 = wblur;
                                                                base = mix(_e3345, (_e3346 / vec3(7f)), vec3((_e3350 * 0.92f)));
                                                                let _e3355 = base;
                                                                let _e3356 = base;
                                                                let _e3365 = wblur;
                                                                base = mix(_e3355, (vec3(dot(_e3356, vec3<f32>(0.3f, 0.59f, 0.11f))) * 1.08f), vec3((_e3365 * 0.22f)));
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                            let _e3370 = submat;
                                            if (_e3370 == 1u) {
                                                {
                                                    metal = 0.94f;
                                                    gloss = 0.96f;
                                                    reflectivity = 0.72f;
                                                }
                                            } else {
                                                let _e3376 = submat;
                                                if (_e3376 == 2u) {
                                                    {
                                                        metal = 0.2f;
                                                        gloss = 0.28f;
                                                        reflectivity = 0.04f;
                                                    }
                                                } else {
                                                    let _e3382 = submat;
                                                    let _e3385 = submat;
                                                    if ((_e3382 == 3u) || (_e3385 == 13u)) {
                                                        {
                                                            metal = 0.65f;
                                                            gloss = 0.52f;
                                                            reflectivity = 0.24f;
                                                        }
                                                    } else {
                                                        let _e3392 = submat;
                                                        if (_e3392 == 14u) {
                                                            {
                                                                metal = 0.35f;
                                                                gloss = 0.24f;
                                                                reflectivity = 0.06f;
                                                            }
                                                        } else {
                                                            let _e3398 = submat;
                                                            if (_e3398 == 4u) {
                                                                {
                                                                    metal = 0.72f;
                                                                    gloss = 0.7f;
                                                                    reflectivity = 0.35f;
                                                                }
                                                            } else {
                                                                {
                                                                    let _e3406 = wblur;
                                                                    gloss = mix(0.8f, 0.9f, _e3406);
                                                                    metal = 0.66f;
                                                                    let _e3409 = kIsInstPass;
                                                                    let _e3411 = frame;
                                                                    let _e3417 = flags;
                                                                    if ((!(_e3409) && (_e3411.rim_shader.w > 0.5f)) && ((_e3417 & kFlagInstanced) == 0u)) {
                                                                        let _e3423 = frame;
                                                                        let _e3427 = frame;
                                                                        local_124 = clamp(((0.42f * _e3423.rim_shader.y) * _e3427.rim_shader.z), 0.08f, 0.9f);
                                                                    } else {
                                                                        local_124 = 0.42f;
                                                                    }
                                                                    let _e3436 = local_124;
                                                                    reflectivity = _e3436;
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    } else {
                                        let _e3437 = kAllowOpaqueMats;
                                        let _e3438 = kIsGlassBlend;
                                        let _e3440 = klass;
                                        if ((_e3437 || _e3438) && (_e3440 == kChrome)) {
                                            {
                                                let _e3443 = draw;
                                                wblur_1 = clamp(_e3443.params.w, 0f, 1f);
                                                let _e3450 = flags;
                                                let _e3454 = flags;
                                                if (((_e3450 & kFlagCutout) != 0u) && ((_e3454 & kFlagNoSlot0_) == 0u)) {
                                                    {
                                                        let _e3459 = t0_;
                                                        if (_e3459.w < 0.35f) {
                                                            discard;
                                                        }
                                                        let _e3463 = t0_;
                                                        alpha_2 = _e3463.w;
                                                    }
                                                }
                                                let _e3465 = flags;
                                                if ((_e3465 & kFlagBlurRim) != 0u) {
                                                    {
                                                        let _e3471 = wblur_1;
                                                        let _e3473 = draw_tint;
                                                        blur_vis_1 = (smoothstep(0.05f, 0.55f, _e3471) * clamp(_e3473.w, 0f, 1f));
                                                        let _e3480 = blur_vis_1;
                                                        if (_e3480 <= 0.004f) {
                                                            discard;
                                                        }
                                                        let _e3483 = flags;
                                                        if ((_e3483 & kFlagSlot1_) != 0u) {
                                                            let _e3487 = t1_;
                                                            local_125 = _e3487;
                                                        } else {
                                                            let _e3488 = t0_;
                                                            local_125 = _e3488;
                                                        }
                                                        let _e3490 = local_125;
                                                        btex_1 = _e3490;
                                                        let _e3496 = btex_1;
                                                        base = mix(vec3<f32>(0.76f, 0.78f, 0.82f), _e3496.xyz, vec3(0.75f));
                                                        let _e3501 = btex_1;
                                                        let _e3503 = blur_vis_1;
                                                        alpha_2 = clamp((_e3501.w * _e3503), 0f, 1f);
                                                        let _e3508 = alpha_2;
                                                        if (_e3508 <= 0.01f) {
                                                            discard;
                                                        }
                                                    }
                                                } else {
                                                    let _e3511 = kAllowOpaqueMats;
                                                    let _e3512 = kIsGlassBlend;
                                                    if (_e3511 || _e3512) {
                                                        {
                                                            let _e3514 = kIsGlassBlend;
                                                            let _e3515 = flags;
                                                            let _e3520 = wblur_1;
                                                            if ((_e3514 && ((_e3515 & kFlagHasBlurMesh) != 0u)) && (_e3520 > 0.35f)) {
                                                                {
                                                                    let _e3527 = wblur_1;
                                                                    alpha_2 = clamp((1f - smoothstep(0.35f, 0.85f, _e3527)), 0f, 1f);
                                                                    is_fading_spoke = true;
                                                                }
                                                            }
                                                            let _e3534 = kAllowOpaqueMats;
                                                            let _e3537 = kIsInstPass;
                                                            let _e3540 = flags;
                                                            let _e3545 = wblur_1;
                                                            let _e3549 = flags;
                                                            if (((((_e3534 && !(kMobileFast)) && !(_e3537)) && ((_e3540 & kFlagHasBlurMesh) == 0u)) && (_e3545 > 0.01f)) && ((_e3549 & kFlagNoSlot0_) == 0u)) {
                                                                {
                                                                    let _e3554 = v_uv0_1;
                                                                    duv_2 = (_e3554 - vec2(0.5f));
                                                                    let _e3559 = t0_;
                                                                    acc_1 = _e3559.xyz;
                                                                    let _e3562 = wblur_1;
                                                                    span_1 = (_e3562 * 0.52f);
                                                                    loop {
                                                                        let _e3569 = k_2;
                                                                        if !((_e3569 <= 3i)) {
                                                                            break;
                                                                        }
                                                                        {
                                                                            let _e3576 = k_2;
                                                                            if (_e3576 == 0i) {
                                                                                continue;
                                                                            }
                                                                            let _e3579 = k_2;
                                                                            let _e3581 = span_1;
                                                                            a_4 = (f32(_e3579) * (_e3581 / 3f));
                                                                            let _e3586 = a_4;
                                                                            ca_1 = cos(_e3586);
                                                                            let _e3589 = a_4;
                                                                            sa_1 = sin(_e3589);
                                                                            let _e3594 = ca_1;
                                                                            let _e3595 = duv_2;
                                                                            let _e3598 = sa_1;
                                                                            let _e3599 = duv_2;
                                                                            let _e3603 = sa_1;
                                                                            let _e3604 = duv_2;
                                                                            let _e3607 = ca_1;
                                                                            let _e3608 = duv_2;
                                                                            ruv_1 = (vec2(0.5f) + vec2<f32>(((_e3594 * _e3595.x) - (_e3598 * _e3599.y)), ((_e3603 * _e3604.x) + (_e3607 * _e3608.y))));
                                                                            let _e3615 = acc_1;
                                                                            let _e3616 = ruv_1;
                                                                            let _e3617 = textureSample(slot0_tex, slot0_smp, _e3616);
                                                                            acc_1 = (_e3615 + _e3617.xyz);
                                                                        }
                                                                        continuing {
                                                                            let _e3573 = k_2;
                                                                            k_2 = (_e3573 + 1i);
                                                                        }
                                                                    }
                                                                    let _e3620 = base;
                                                                    let _e3621 = acc_1;
                                                                    let _e3625 = wblur_1;
                                                                    base = mix(_e3620, (_e3621 / vec3(7f)), vec3((_e3625 * 0.88f)));
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e3630 = submat;
                                                if (_e3630 == 24u) {
                                                    {
                                                        let _e3633 = flags;
                                                        if ((_e3633 & kFlagSlot1_) != 0u) {
                                                            let _e3637 = t1_;
                                                            local_126 = (_e3637.xyz * 0.55f);
                                                        } else {
                                                            local_126 = vec3<f32>(0.32f, 0.33f, 0.35f);
                                                        }
                                                        let _e3646 = local_126;
                                                        base = _e3646;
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
                                            let _e3653 = kAllowOpaqueMats;
                                            let _e3654 = klass;
                                            if (_e3653 && (_e3654 == kWorld)) {
                                                {
                                                    let _e3657 = draw_tint;
                                                    base = _e3657.xyz;
                                                    reflectivity = 0.02f;
                                                    gloss = 0.05f;
                                                }
                                            } else {
                                                let _e3661 = kAllowOpaqueMats;
                                                let _e3662 = klass;
                                                if (_e3661 && (_e3662 == kCarbon)) {
                                                    {
                                                        let _e3665 = flags;
                                                        if ((_e3665 & kFlagSlot1_) != 0u) {
                                                            let _e3669 = t1_;
                                                            local_127 = _e3669.w;
                                                        } else {
                                                            local_127 = 0.5f;
                                                        }
                                                        let _e3673 = local_127;
                                                        cf_weave = _e3673;
                                                        let _e3679 = cf_weave;
                                                        base = mix(vec3(0.015f), vec3(0.055f), vec3(_e3679));
                                                        is_clearcoat = true;
                                                        coat_uses_smooth_normal = true;
                                                        let _e3684 = submat;
                                                        if (_e3684 == 25u) {
                                                            local_128 = 0.05f;
                                                        } else {
                                                            local_128 = 0.12f;
                                                        }
                                                        let _e3690 = local_128;
                                                        paint_metallic = _e3690;
                                                        paint_scale = 1f;
                                                        let _e3692 = submat;
                                                        if (_e3692 == 25u) {
                                                            local_129 = 0.03f;
                                                        } else {
                                                            local_129 = 0.06f;
                                                        }
                                                        let _e3698 = local_129;
                                                        reflectivity = _e3698;
                                                        let _e3699 = submat;
                                                        if (_e3699 == 25u) {
                                                            local_130 = 0.65f;
                                                        } else {
                                                            local_130 = 0.9f;
                                                        }
                                                        let _e3705 = local_130;
                                                        gloss = _e3705;
                                                    }
                                                } else {
                                                    let _e3706 = kAllowOpaqueMats;
                                                    let _e3707 = klass;
                                                    if (_e3706 && (_e3707 == kOpaque)) {
                                                        {
                                                            let _e3710 = flags;
                                                            let _e3714 = flags;
                                                            let _e3719 = flags;
                                                            if ((((_e3710 & kFlagCutout) != 0u) && ((_e3714 & kFlagGrille) == 0u)) && ((_e3719 & kFlagNoSlot0_) == 0u)) {
                                                                {
                                                                    let _e3724 = t0_;
                                                                    if (_e3724.w < 0.35f) {
                                                                        discard;
                                                                    }
                                                                    let _e3728 = t0_;
                                                                    alpha_2 = _e3728.w;
                                                                }
                                                            }
                                                            let _e3730 = flags;
                                                            if ((_e3730 & kFlagGrille) != 0u) {
                                                                {
                                                                    gloss = 0.25f;
                                                                    reflectivity = 0.04f;
                                                                }
                                                            } else {
                                                                let _e3736 = flags;
                                                                if ((_e3736 & kFlagFlat) != 0u) {
                                                                    {
                                                                        gloss = 0.15f;
                                                                        reflectivity = 0.03f;
                                                                    }
                                                                } else {
                                                                    let _e3742 = submat;
                                                                    if (_e3742 == 26u) {
                                                                        {
                                                                            let _e3745 = flags;
                                                                            if ((_e3745 & kFlagNoSlot0_) == 0u) {
                                                                                let _e3749 = t0_;
                                                                                local_131 = _e3749.xyz;
                                                                            } else {
                                                                                local_131 = vec3(0.75f);
                                                                            }
                                                                            let _e3754 = local_131;
                                                                            base = _e3754;
                                                                            metal = 0.82f;
                                                                            gloss = 0.9f;
                                                                            reflectivity = 0.65f;
                                                                            diffuse_scale = 0.3f;
                                                                        }
                                                                    } else {
                                                                        let _e3759 = submat;
                                                                        if (_e3759 == 27u) {
                                                                            {
                                                                                let _e3762 = flags;
                                                                                if ((_e3762 & kFlagNoSlot0_) == 0u) {
                                                                                    let _e3766 = t0_;
                                                                                    local_132 = _e3766.xyz;
                                                                                } else {
                                                                                    local_132 = vec3(0.4f);
                                                                                }
                                                                                let _e3771 = local_132;
                                                                                base = (_e3771 * 0.3f);
                                                                                metal = 0.45f;
                                                                                gloss = 0.5f;
                                                                                reflectivity = 0.12f;
                                                                            }
                                                                        } else {
                                                                            let _e3777 = submat;
                                                                            if (_e3777 == 28u) {
                                                                                {
                                                                                    let _e3780 = flags;
                                                                                    if ((_e3780 & kFlagNoSlot0_) != 0u) {
                                                                                        base = vec3<f32>(0.045f, 0.047f, 0.05f);
                                                                                    } else {
                                                                                        let _e3790 = t0_;
                                                                                        let _e3792 = t0_;
                                                                                        let _e3796 = draw;
                                                                                        base = (mix(vec3(0f), _e3790.xyz, vec3(_e3792.w)) * _e3796.tint.xyz);
                                                                                    }
                                                                                    gloss = 0.18f;
                                                                                    reflectivity = 0.03f;
                                                                                }
                                                                            } else {
                                                                                let _e3802 = submat;
                                                                                if (_e3802 == 29u) {
                                                                                    {
                                                                                        let _e3805 = flags;
                                                                                        if ((_e3805 & kFlagNoSlot0_) == 0u) {
                                                                                            let _e3811 = t0_;
                                                                                            local_133 = mix(vec3(0.45f), clamp(_e3811.xyz, vec3(0f), vec3(1f)), vec3(0.55f));
                                                                                        } else {
                                                                                            local_133 = vec3(1f);
                                                                                        }
                                                                                        let _e3824 = local_133;
                                                                                        ao_r = _e3824;
                                                                                        let _e3830 = ao_r;
                                                                                        base = (vec3<f32>(0.55f, 0.02f, 0.02f) * _e3830);
                                                                                        gloss = 0.62f;
                                                                                        reflectivity = 0.045f;
                                                                                    }
                                                                                } else {
                                                                                    let _e3834 = submat;
                                                                                    if (_e3834 == 18u) {
                                                                                        {
                                                                                            let _e3837 = flags;
                                                                                            if ((_e3837 & kFlagNoSlot0_) == 0u) {
                                                                                                let _e3843 = t0_;
                                                                                                local_134 = mix(vec3(0.35f), clamp(_e3843.xyz, vec3(0f), vec3(1f)), vec3(0.65f));
                                                                                            } else {
                                                                                                local_134 = vec3(1f);
                                                                                            }
                                                                                            let _e3856 = local_134;
                                                                                            ao = _e3856;
                                                                                            let _e3858 = flags;
                                                                                            if ((_e3858 & kFlagSlot1_) != 0u) {
                                                                                                let _e3866 = t1_;
                                                                                                local_135 = mix(vec3<f32>(0.028f, 0.03f, 0.033f), (_e3866.xyz * 0.35f), vec3(0.7f));
                                                                                            } else {
                                                                                                local_135 = vec3<f32>(0.028f, 0.03f, 0.033f);
                                                                                            }
                                                                                            let _e3878 = local_135;
                                                                                            uc = _e3878;
                                                                                            let _e3880 = uc;
                                                                                            let _e3881 = ao;
                                                                                            base = (_e3880 * _e3881);
                                                                                            gloss = 0.1f;
                                                                                            reflectivity = 0.02f;
                                                                                        }
                                                                                    } else {
                                                                                        let _e3885 = flags;
                                                                                        if ((_e3885 & kFlagNoSlot0_) != 0u) {
                                                                                            {
                                                                                                base = vec3<f32>(0.04f, 0.042f, 0.046f);
                                                                                                gloss = 0.15f;
                                                                                                reflectivity = 0.025f;
                                                                                            }
                                                                                        } else {
                                                                                            let _e3895 = t0_;
                                                                                            let _e3899 = n_geom;
                                                                                            if ((_e3895.w < 0.1f) && (_e3899.y < -0.45f)) {
                                                                                                {
                                                                                                    let _e3911 = t0_;
                                                                                                    base = (vec3<f32>(0.03f, 0.032f, 0.035f) * mix(vec3(0.4f), clamp(_e3911.xyz, vec3(0f), vec3(1f)), vec3(0.6f)));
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
            let _e3924 = kAllowOpaqueMats;
            let _e3927 = kIsInstPass;
            let _e3931 = klass;
            let _e3933 = klass;
            let _e3936 = klass;
            let _e3939 = klass;
            let _e3942 = klass;
            let _e3944 = flags;
            if (((_e3924 && !(kCarClean)) && !((kMobileFast && _e3927))) && (((((_e3931 == kPaint) || (_e3933 == kOpaque)) || (_e3936 == kCarbon)) || (_e3939 == kRim)) || ((_e3942 == kLamp) && ((_e3944 & kFlagDamageMap) != 0u)))) {
                {
                    let _e3951 = kIsInstPass;
                    let _e3952 = flags;
                    inst_dd = (_e3951 || ((_e3952 & kFlagInstanced) != 0u));
                    let _e3958 = frame;
                    dmg_zones_v = _e3958.damage_zones;
                    let _e3961 = frame;
                    dmg_scratch_v = _e3961.damage_dirt.w;
                    let _e3965 = frame;
                    body_dirt_v = _e3965.damage_dirt.x;
                    let _e3969 = inst_dd;
                    if _e3969 {
                        {
                            let _e3970 = v_instance_1;
                            let _e3972 = global.car_instances[_e3970];
                            zbits = u32(round(max(_e3972.pad.y, 0f)));
                            let _e3980 = zbits;
                            let _e3984 = zbits;
                            let _e3990 = zbits;
                            let _e3996 = zbits;
                            dmg_zones_v = (vec4<f32>(f32((_e3980 & 63u)), f32(((_e3984 >> 6u) & 63u)), f32(((_e3990 >> 12u) & 63u)), f32(((_e3996 >> 18u) & 63u))) * 0.015873017f);
                            let _e4007 = v_instance_1;
                            let _e4009 = global.car_instances[_e4007];
                            dmg_scratch_v = clamp(_e4009.pad.z, 0f, 1f);
                            let _e4015 = v_instance_1;
                            let _e4017 = global.car_instances[_e4015];
                            dbits = u32(round(max(_e4017.pad.w, 0f)));
                            let _e4025 = dbits;
                            body_dirt_v = (f32((_e4025 & 255u)) * 0.003921569f);
                        }
                    }
                    let _e4035 = v_local_pos_1;
                    let _e4039 = dmg_zones_v;
                    z_front = (smoothstep(0.65f, 1.95f, -(_e4035.z)) * _e4039.x);
                    let _e4045 = v_local_pos_1;
                    let _e4048 = dmg_zones_v;
                    z_rear = (smoothstep(0.65f, 1.95f, _e4045.z) * _e4048.y);
                    let _e4054 = v_local_pos_1;
                    let _e4058 = dmg_zones_v;
                    x_left = (smoothstep(0.5f, 0.95f, -(_e4054.x)) * _e4058.z);
                    let _e4064 = v_local_pos_1;
                    let _e4067 = dmg_zones_v;
                    x_right = (smoothstep(0.5f, 0.95f, _e4064.x) * _e4067.w);
                    let _e4071 = z_front;
                    let _e4072 = z_rear;
                    let _e4074 = x_left;
                    let _e4075 = x_right;
                    local_dmg = clamp(max(max(_e4071, _e4072), max(_e4074, _e4075)), 0f, 1f);
                    let _e4082 = local_dmg;
                    let _e4085 = dmg_scratch_v;
                    if ((_e4082 > 0.02f) && (_e4085 > 0.01f)) {
                        {
                            let _e4089 = local_dmg;
                            let _e4090 = dmg_scratch_v;
                            dmg_amt = clamp((_e4089 * _e4090), 0f, 1f);
                            let _e4096 = kIsPlayerDrive;
                            let _e4098 = inst_dd;
                            if ((kMobileFast || _e4096) || _e4098) {
                                local_136 = 0.55f;
                            } else {
                                let _e4103 = v_local_pos_1;
                                let _e4107 = v_local_pos_1;
                                let _e4112 = v_local_pos_1;
                                let _e4117 = fbm(vec2<f32>(((_e4103.z * 7.5f) + (_e4107.x * 3f)), (_e4112.y * 22f)));
                                local_136 = smoothstep(0.48f, 0.84f, _e4117);
                            }
                            let _e4120 = local_136;
                            streak = _e4120;
                            let _e4129 = flags;
                            if ((_e4129 & kFlagDamageMap) != 0u) {
                                {
                                    let _e4133 = v_uv0_1;
                                    let _e4134 = textureSample(damage_map_tex, damage_map_smp, _e4133);
                                    dm = _e4134;
                                    let _e4136 = dm;
                                    let _e4138 = t0_;
                                    alpha_delta = clamp((_e4136.w - _e4138.w), 0f, 1f);
                                    let _e4147 = dm;
                                    let _e4149 = t0_;
                                    let _e4155 = t0_;
                                    let _e4157 = dm;
                                    opaque_delta = (smoothstep(0.08f, 0.35f, length((_e4147.xyz - _e4149.xyz))) * step(0.95f, min(_e4155.w, _e4157.w)));
                                    let _e4163 = alpha_delta;
                                    let _e4164 = opaque_delta;
                                    tex_dmg = max(_e4163, _e4164);
                                    let _e4167 = tex_dmg;
                                    let _e4170 = dmg_amt;
                                    let _e4175 = dmg_amt;
                                    scratch_mask = clamp(((_e4167 * smoothstep(0.02f, 0.55f, _e4170)) * (0.45f + (0.55f * _e4175))), 0f, 0.92f);
                                    let _e4182 = dm;
                                    dm_safe = min(_e4182.xyz, vec3(0.36f));
                                    let _e4198 = tex_dmg;
                                    bare_metal = mix(vec3<f32>(0.1f, 0.105f, 0.115f), vec3<f32>(0.28f, 0.3f, 0.33f), vec3(smoothstep(0.45f, 0.85f, _e4198)));
                                    let _e4203 = dm_safe;
                                    let _e4204 = bare_metal;
                                    let _e4207 = tex_dmg;
                                    dmg_col = mix(_e4203, _e4204, vec3((smoothstep(0.5f, 0.9f, _e4207) * 0.55f)));
                                }
                            } else {
                                {
                                    let _e4213 = v_uv0_1;
                                    let _e4216 = textureSample(shared_dirt_pattern_tex, shared_dirt_pattern_smp, (_e4213 * 4f));
                                    dp_4 = _e4216.xyz;
                                    let _e4219 = streak;
                                    let _e4220 = dmg_amt;
                                    scratch_mask = clamp(((_e4219 * _e4220) * 0.65f), 0f, 0.65f);
                                    let _e4231 = dp_4;
                                    dmg_col = mix(vec3<f32>(0.12f, 0.125f, 0.135f), min(_e4231, vec3(0.28f)), vec3(0.35f));
                                }
                            }
                            let _e4238 = base;
                            let _e4239 = dmg_col;
                            let _e4240 = scratch_mask;
                            base = mix(_e4238, _e4239, vec3(_e4240));
                            let _e4243 = gloss;
                            let _e4245 = scratch_mask;
                            gloss = mix(_e4243, 0.14f, (_e4245 * 0.85f));
                            let _e4249 = metal;
                            let _e4253 = scratch_mask;
                            metal = mix(_e4249, 0.45f, smoothstep(0.5f, 0.88f, _e4253));
                            let _e4256 = coat_mask;
                            let _e4258 = scratch_mask;
                            coat_mask = (_e4256 * (1f - (_e4258 * 0.92f)));
                        }
                    }
                    let _e4263 = body_dirt_v;
                    if (_e4263 > 0.01f) {
                        {
                            let _e4269 = v_local_pos_1;
                            low_mask = (1f - smoothstep(0.02f, 0.76f, _e4269.y));
                            let _e4274 = v_local_pos_1;
                            let _e4278 = v_local_pos_1;
                            let _e4282 = v_local_pos_1;
                            dirt_uv = ((_e4274.xz * 0.75f) + vec2<f32>((_e4278.y * 0.9f), (_e4282.y * 0.6f)));
                            let _e4289 = dirt_uv;
                            let _e4292 = textureSample(shared_dirt_pattern_tex, shared_dirt_pattern_smp, (_e4289 * 2.5f));
                            dpat = _e4292;
                            let _e4294 = inst_dd;
                            let _e4296 = frame;
                            has_car_dirt = (!(_e4294) && ((u32((max(_e4296.rim_tint_dirt.w, 0f) + 0.5f)) & 1u) != 0u));
                            let _e4314 = has_car_dirt;
                            let _e4315 = flags;
                            let _e4320 = klass;
                            let _e4323 = klass;
                            if (((_e4314 && ((_e4315 & kFlagNoSlot0_) == 0u)) && (_e4320 != kRim)) && (_e4323 != kCarbon)) {
                                {
                                    let _e4326 = v_uv0_1;
                                    let _e4327 = textureSample(shared_dirt_mask_tex, shared_dirt_mask_smp, _e4326);
                                    dmsk = _e4327;
                                    let _e4329 = dmsk;
                                    let _e4331 = dmsk;
                                    let _e4333 = dmsk;
                                    m_1 = clamp(max(_e4329.x, max(_e4331.y, _e4333.w)), 0.05f, 1f);
                                    let _e4340 = body_dirt_v;
                                    let _e4343 = low_mask;
                                    let _e4346 = m_1;
                                    dirt = clamp(((_e4340 * mix(0.45f, 1.05f, _e4343)) * _e4346), 0f, 0.9f);
                                }
                            } else {
                                {
                                    let _e4351 = dirt_uv;
                                    let _e4354 = textureSample(shared_dirt_mask_tex, shared_dirt_mask_smp, (_e4351 * 1.2f));
                                    dmsk_1 = _e4354;
                                    let _e4356 = dmsk_1;
                                    let _e4358 = dmsk_1;
                                    m_1 = clamp(max(_e4356.x, _e4358.w), 0.15f, 1f);
                                    let _e4364 = body_dirt_v;
                                    let _e4365 = low_mask;
                                    let _e4371 = m_1;
                                    dirt = clamp(((_e4364 * ((_e4365 * 0.85f) + 0.2f)) * _e4371), 0f, 0.88f);
                                }
                            }
                            let _e4380 = dpat;
                            mud_col = mix(vec3<f32>(0.18f, 0.12f, 0.075f), (_e4380.xyz * 0.45f), vec3(0.65f));
                            let _e4388 = base;
                            let _e4389 = mud_col;
                            let _e4390 = dirt;
                            base = mix(_e4388, _e4389, vec3(_e4390));
                            let _e4393 = gloss;
                            let _e4395 = dirt;
                            gloss = mix(_e4393, 0.08f, (_e4395 * 0.92f));
                            let _e4399 = metal;
                            let _e4401 = dirt;
                            metal = mix(_e4399, 0f, (_e4401 * 0.95f));
                            let _e4405 = coat_mask;
                            let _e4407 = dirt;
                            coat_mask = (_e4405 * (1f - (_e4407 * 0.95f)));
                        }
                    }
                }
            }
            let _e4414 = v_occlusion_1;
            occlusion = mix(0.35f, 1f, _e4414);
            let _e4417 = klass;
            let _e4419 = frame;
            ext_cabin = ((_e4417 == kInterior) && (_e4419.shadow_bias.y < 0.5f));
            let _e4426 = klass;
            let _e4428 = klass;
            let _e4431 = klass;
            let _e4433 = submat;
            if (((_e4426 == kInterior) || (_e4428 == kGauge)) || ((_e4431 == kChrome) && (_e4433 == 24u))) {
                {
                    let _e4438 = occlusion;
                    let _e4439 = ext_cabin;
                    if _e4439 {
                        local_137 = 0.44f;
                    } else {
                        local_137 = 0.72f;
                    }
                    let _e4443 = local_137;
                    occlusion = (_e4438 * _e4443);
                }
            }
            let _e4445 = frame;
            let _e4452 = safe_unit(_e4445.key_light.xyz, vec3<f32>(0f, 1f, 0f));
            key = _e4452;
            let _e4454 = view;
            let _e4455 = key;
            let _e4456 = safe_half_vec(_e4454, _e4455);
            h_6 = _e4456;
            let _e4458 = n_6;
            let _e4459 = h_6;
            nh_3 = clamp(dot(_e4458, _e4459), 0f, 1f);
            let _e4465 = n_6;
            let _e4466 = key;
            ndl = clamp(dot(_e4465, _e4466), 0f, 1f);
            let _e4472 = ext_cabin;
            if _e4472 {
                let _e4473 = ndl;
                ndl = (_e4473 * 0.16f);
            }
            let _e4492 = occlusion;
            occ_refl = _e4492;
            let _e4499 = frame;
            if (kDriveMode || (_e4499.drive.w > 0.5f)) {
                {
                    let _e4505 = frame;
                    let _e4508 = frame;
                    if (dot(_e4505.drive.xyz, _e4508.drive.xyz) > 0.000001f) {
                        let _e4514 = frame;
                        local_138 = normalize(_e4514.drive.xyz);
                    } else {
                        local_138 = vec3<f32>(0f, 1f, 0f);
                    }
                    let _e4523 = local_138;
                    up_3 = _e4523;
                    let _e4524 = frame;
                    if (_e4524.car_sun_color.w >= 0f) {
                        let _e4529 = frame;
                        local_140 = _e4529.car_sun_color.xyz;
                    } else {
                        let _e4532 = frame;
                        if (_e4532.sun_color.w >= 0f) {
                            let _e4537 = frame;
                            local_139 = (_e4537.sun_color.xyz * 0.48f);
                        } else {
                            local_139 = vec3<f32>(0.46536f, 0.401184f, 0.28032f);
                        }
                        let _e4553 = local_139;
                        local_140 = _e4553;
                    }
                    let _e4555 = local_140;
                    sun_col_1 = _e4555;
                    let _e4557 = frame;
                    if (_e4557.sun_color.w >= 0f) {
                        let _e4562 = frame;
                        local_141 = _e4562.car_light_top.xyz;
                    } else {
                        local_141 = kSkyColour;
                    }
                    let _e4566 = local_141;
                    sky_col = _e4566;
                    let _e4568 = frame;
                    if (_e4568.sun_color.w >= 0f) {
                        let _e4573 = frame;
                        local_142 = _e4573.car_light_bot.xyz;
                    } else {
                        local_142 = kGroundColour;
                    }
                    let _e4577 = local_142;
                    gnd_col_1 = _e4577;
                    let _e4579 = frame;
                    if (_e4579.track_light_color.w > 0.5f) {
                        let _e4584 = sun_col_1;
                        let _e4585 = frame;
                        sun_col_1 = (_e4584 * _e4585.track_light_color.xyz);
                    }
                    let _e4589 = frame;
                    if (_e4589.track_dark_color.w > 0.001f) {
                        {
                            let _e4594 = gnd_col_1;
                            let _e4595 = frame;
                            let _e4598 = frame;
                            gnd_col_1 = mix(_e4594, _e4595.track_dark_color.xyz, vec3(clamp(_e4598.track_dark_color.w, 0f, 1f)));
                        }
                    }
                    let _e4606 = frame;
                    if (_e4606.ground_color.w >= -0.5f) {
                        let _e4612 = frame;
                        local_143 = (_e4612.ground_color.xyz * 0.16f);
                    } else {
                        local_143 = vec3(0f);
                    }
                    let _e4620 = local_143;
                    world_gnd_bounce = _e4620;
                    let _e4622 = gnd_col_1;
                    let _e4623 = world_gnd_bounce;
                    let _e4624 = sky_col;
                    gnd_col_1 = max(_e4622, max(_e4623, min((_e4624 * 0.08f), vec3(0.018f))));
                    let _e4632 = frame;
                    if (_e4632.sun_color.w >= 0f) {
                        let _e4637 = frame;
                        local_144 = clamp(_e4637.sun_color.w, 0f, 1f);
                    } else {
                        let _e4643 = frame;
                        local_144 = clamp(_e4643.shadow.z, 0f, 1f);
                    }
                    let _e4650 = local_144;
                    shadow_scale = _e4650;
                    let _e4652 = kIsInstPass;
                    let _e4653 = kIsGlassBlend;
                    let _e4655 = flags;
                    fast_car_sh = (_e4652 || ((kMobileFast && _e4653) && ((_e4655 & kFlagInstanced) != 0u)));
                    let _e4662 = shadow_scale;
                    let _e4665 = ndl;
                    if ((_e4662 > 0.001f) && (_e4665 > 0f)) {
                        let _e4669 = v_position_1;
                        let _e4670 = n_geom;
                        let _e4671 = fast_car_sh;
                        let _e4672 = drive_shadow(_e4669, _e4670, _e4671);
                        local_145 = _e4672;
                    } else {
                        local_145 = 1f;
                    }
                    let _e4675 = local_145;
                    raw_lit = _e4675;
                    let _e4679 = ndl;
                    term_w = smoothstep(0.01f, 0.1f, _e4679);
                    let _e4684 = raw_lit;
                    let _e4685 = term_w;
                    let _e4687 = shadow_scale;
                    lit_2 = mix(1f, mix(1f, _e4684, _e4685), _e4687);
                    let _e4695 = n_6;
                    let _e4696 = key;
                    let _e4700 = shadow_scale;
                    sun_hemi = mix(1f, mix(0.56f, 1f, smoothstep(-0.25f, 0.25f, dot(_e4695, _e4696))), _e4700);
                    let _e4704 = n_6;
                    let _e4705 = up_3;
                    sh_u = clamp((0.5f + (0.5f * dot(_e4704, _e4705))), 0f, 1f);
                    if kMobileFast {
                        let _e4713 = sh_u;
                        let _e4714 = sh_u;
                        local_146 = (_e4713 * _e4714);
                    } else {
                        let _e4716 = sh_u;
                        local_146 = pow(_e4716, 1.85f);
                    }
                    let _e4720 = local_146;
                    sh_t = (_e4720 * 0.56f);
                    let _e4725 = lit_2;
                    let _e4726 = sun_hemi;
                    let _e4729 = shadow_scale;
                    let _e4731 = shadow_ambient_tint(((1f - (_e4725 * _e4726)) * _e4729));
                    sh_amb_tint = _e4731;
                    let _e4733 = frame;
                    if (_e4733.sun_color.w >= 0f) {
                        let _e4738 = frame;
                        local_147 = clamp(_e4738.car_light_top.w, 0.55f, 1.45f);
                    } else {
                        local_147 = 1f;
                    }
                    let _e4746 = local_147;
                    car_ibl_amb = _e4746;
                    let _e4748 = sun_col_1;
                    let _e4749 = ndl;
                    let _e4751 = lit_2;
                    let _e4755 = occlusion;
                    let _e4758 = gnd_col_1;
                    let _e4759 = sky_col;
                    let _e4760 = sh_t;
                    let _e4763 = occlusion;
                    let _e4765 = sh_amb_tint;
                    let _e4767 = sun_hemi;
                    let _e4769 = car_ibl_amb;
                    diffuse_light = ((((_e4748 * _e4749) * _e4751) * mix(0.6f, 1f, _e4755)) + ((((mix(_e4758, _e4759, vec3(_e4760)) * _e4763) * _e4765) * _e4767) * _e4769));
                    let _e4772 = kIsGlassBlend;
                    let _e4774 = flags;
                    skip_inst_glass_lights = ((kMobileFast && _e4772) && ((_e4774 & kFlagInstanced) != 0u));
                    if kMobileFast {
                        let _e4780 = kIsInstPass;
                        if _e4780 {
                            local_148 = 2i;
                        } else {
                            local_148 = 4i;
                        }
                        let _e4784 = local_148;
                        local_149 = _e4784;
                    } else {
                        local_149 = 24i;
                    }
                    let _e4787 = local_149;
                    hl_cap = _e4787;
                    let _e4789 = headlights;
                    let _e4795 = hl_cap;
                    hl_count = min(i32((_e4789.count_night.x + 0.5f)), _e4795);
                    let _e4798 = headlights;
                    hl_night = _e4798.count_night.y;
                    let _e4803 = skip_inst_glass_lights;
                    let _e4806 = hl_count;
                    let _e4810 = hl_night;
                    if kMobileFast {
                        local_150 = 0.02f;
                    } else {
                        local_150 = 0.004f;
                    }
                    let _e4814 = local_150;
                    let _e4818 = kIsInstPass;
                    let _e4821 = eye_dist;
                    if ((((!(kCarDayOnly) && !(_e4803)) && (_e4806 > 0i)) && (_e4810 > _e4814)) && ((!(kMobileFast) || !(_e4818)) || (_e4821 < 36f))) {
                        {
                            loop {
                                let _e4831 = i_3;
                                let _e4832 = hl_count;
                                if !((_e4831 < _e4832)) {
                                    break;
                                }
                                {
                                    let _e4838 = i_3;
                                    let _e4841 = headlights.beams[_e4838];
                                    origin = _e4841.origin_range.xyz;
                                    let _e4845 = i_3;
                                    let _e4848 = headlights.beams[_e4845];
                                    range = _e4848.origin_range.w;
                                    let _e4852 = v_position_1;
                                    let _e4853 = origin;
                                    to_p = (_e4852 - _e4853);
                                    let _e4856 = to_p;
                                    let _e4857 = to_p;
                                    d2_1 = dot(_e4856, _e4857);
                                    let _e4860 = d2_1;
                                    let _e4861 = range;
                                    let _e4862 = range;
                                    let _e4865 = d2_1;
                                    if ((_e4860 >= (_e4861 * _e4862)) || (_e4865 < 1.2f)) {
                                        continue;
                                    }
                                    let _e4869 = i_3;
                                    let _e4872 = headlights.beams[_e4869];
                                    bdir = _e4872.dir_power.xyz;
                                    let _e4876 = to_p;
                                    let _e4877 = bdir;
                                    if (dot(_e4876, _e4877) <= 0.35f) {
                                        continue;
                                    }
                                    let _e4881 = i_3;
                                    let _e4884 = headlights.beams[_e4881];
                                    let _e4886 = v_position_1;
                                    c_10 = (_e4884.proj * vec4<f32>(_e4886.x, _e4886.y, _e4886.z, 1f));
                                    let _e4894 = c_10;
                                    if (_e4894.w <= 0.1f) {
                                        continue;
                                    }
                                    let _e4898 = c_10;
                                    let _e4900 = c_10;
                                    buv = (((_e4898.xy / vec2(_e4900.w)) * 0.5f) + vec2(0.5f));
                                    let _e4910 = buv;
                                    let _e4914 = buv;
                                    let _e4919 = buv;
                                    let _e4924 = buv;
                                    if ((((_e4910.x <= 0f) || (_e4914.x >= 1f)) || (_e4919.y <= 0f)) || (_e4924.y >= 1f)) {
                                        continue;
                                    }
                                    let _e4929 = buv;
                                    let _e4930 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e4929);
                                    ck = _e4930;
                                    let _e4932 = ck;
                                    let _e4934 = ck;
                                    let _e4937 = ck;
                                    let _e4940 = ck;
                                    pattern = (max(max(_e4932.x, _e4934.y), _e4937.z) * max(_e4940.w, 0.25f));
                                    let _e4946 = d2_1;
                                    dist = sqrt(_e4946);
                                    let _e4950 = dist;
                                    let _e4951 = range;
                                    att = pow(clamp(f32((1f - (_e4950 / _e4951))), 0f, 1f), 1.45f);
                                    let _e4963 = buv;
                                    let _e4970 = buv;
                                    let _e4978 = buv;
                                    let _e4986 = buv;
                                    edge_1 = (((smoothstep(0f, 0.08f, f32(_e4963.x)) * (1f - smoothstep(0.92f, 1f, f32(_e4970.x)))) * smoothstep(0f, 0.08f, f32(_e4978.y))) * (1f - smoothstep(0.92f, 1f, f32(_e4986.y))));
                                    let _e4993 = n_6;
                                    let _e4994 = to_p;
                                    let _e4996 = dist;
                                    facing = max(dot(_e4993, vec3<f32>((-(_e4994) / vec3(_e4996)))), 0f);
                                    let _e5004 = hl_sum;
                                    let _e5005 = i_3;
                                    let _e5008 = headlights.beams[_e5005];
                                    let _e5011 = pattern;
                                    let _e5013 = att;
                                    let _e5015 = edge_1;
                                    let _e5017 = facing;
                                    let _e5019 = i_3;
                                    let _e5022 = headlights.beams[_e5019];
                                    hl_sum = (_e5004 + (((((_e5008.color.xyz * _e5011) * _e5013) * _e5015) * _e5017) * _e5022.dir_power.w));
                                }
                                continuing {
                                    let _e4835 = i_3;
                                    i_3 = (_e4835 + 1i);
                                }
                            }
                            let _e5027 = diffuse_light;
                            let _e5028 = hl_sum;
                            let _e5029 = hl_night;
                            diffuse_light = (_e5027 + ((_e5028 * _e5029) * 0.85f));
                        }
                    }
                    if kMobileFast {
                        local_151 = 2i;
                    } else {
                        local_151 = 6i;
                    }
                    let _e5037 = local_151;
                    dyn_cap = _e5037;
                    let _e5039 = frame;
                    let _e5046 = dyn_cap;
                    dyn_count = clamp(i32((_e5039.dyn_light_meta.x + 0.5f)), 0i, _e5046);
                    let _e5050 = skip_inst_glass_lights;
                    let _e5053 = dyn_count;
                    if ((!(kCarDayOnly) && !(_e5050)) && (_e5053 > 0i)) {
                        {
                            let _e5062 = gloss;
                            let _e5064 = geom_spec_var;
                            let _e5065 = spec_aa_power(mix(12f, 220f, _e5062), _e5064);
                            std_pow = f32(_e5065);
                            let _e5071 = geom_spec_var;
                            dyn_coat_alpha = sqrt(clamp((0.0081f + _e5071), 0.0001f, 0.9f));
                            let _e5078 = frame;
                            if (_e5078.ground_color.w >= -0.5f) {
                                local_152 = 1f;
                            } else {
                                local_152 = 0f;
                            }
                            let _e5087 = local_152;
                            let _e5090 = up_3;
                            let _e5091 = key;
                            let _e5096 = frame;
                            day_sun_k = ((_e5087 * smoothstep(0.06f, 0.3f, dot(_e5090, _e5091))) * (1f - clamp(_e5096.sky_color.w, 0f, 1f)));
                            loop {
                                let _e5107 = i_4;
                                let _e5108 = dyn_count;
                                if !((_e5107 < _e5108)) {
                                    break;
                                }
                                {
                                    let _e5114 = i_4;
                                    let _e5117 = frame.dyn_light_pos[_e5114];
                                    lpos = _e5117.xyz;
                                    let _e5120 = i_4;
                                    let _e5123 = frame.dyn_light_pos[_e5120];
                                    radius_1 = max(_e5123.w, 0.5f);
                                    let _e5128 = lpos;
                                    let _e5129 = v_position_1;
                                    to_l = (_e5128 - _e5129);
                                    let _e5132 = to_l;
                                    let _e5133 = to_l;
                                    d2_2 = dot(_e5132, _e5133);
                                    let _e5136 = radius_1;
                                    let _e5137 = radius_1;
                                    r2_1 = (_e5136 * _e5137);
                                    let _e5140 = d2_2;
                                    let _e5141 = r2_1;
                                    let _e5143 = d2_2;
                                    if ((_e5140 >= _e5141) || (_e5143 < 0.0001f)) {
                                        continue;
                                    }
                                    let _e5147 = d2_2;
                                    dist_1 = sqrt(_e5147);
                                    let _e5150 = to_l;
                                    let _e5151 = dist_1;
                                    L = vec3<f32>((_e5150 / vec3(_e5151)));
                                    let _e5156 = n_6;
                                    let _e5157 = L;
                                    ndl_l = max(dot(_e5156, _e5157), 0f);
                                    let _e5162 = ndl_l;
                                    if (_e5162 <= 0.001f) {
                                        continue;
                                    }
                                    let _e5165 = d2_2;
                                    let _e5166 = r2_1;
                                    ratio = f32((_e5165 / _e5166));
                                    let _e5171 = ratio;
                                    let _e5172 = ratio;
                                    win = clamp((1f - (_e5171 * _e5172)), 0f, 1f);
                                    let _e5179 = win;
                                    let _e5180 = win;
                                    let _e5184 = d2_2;
                                    att_1 = ((_e5179 * _e5180) / f32((1f + (0.28f * _e5184))));
                                    let _e5190 = i_4;
                                    let _e5193 = frame.dyn_light_col[_e5190];
                                    raw_lc = _e5193.xyz;
                                    let _e5196 = raw_lc;
                                    let _e5198 = raw_lc;
                                    let _e5203 = raw_lc;
                                    let _e5205 = raw_lc;
                                    is_red_brake = ((_e5196.x > (_e5198.y * 4.5f)) && (_e5203.x > (_e5205.z * 6f)));
                                    let _e5212 = is_red_brake;
                                    if _e5212 {
                                        let _e5215 = day_sun_k;
                                        local_153 = mix(1f, 0.05f, _e5215);
                                    } else {
                                        let _e5219 = day_sun_k;
                                        local_153 = mix(1f, 0.65f, _e5219);
                                    }
                                    let _e5222 = local_153;
                                    dyn_day_atten = _e5222;
                                    let _e5224 = raw_lc;
                                    let _e5225 = att_1;
                                    let _e5226 = dyn_day_atten;
                                    lcol = (_e5224 * (_e5225 * _e5226));
                                    let _e5230 = i_4;
                                    let _e5233 = frame.dyn_light_col[_e5230];
                                    spec_s = max(_e5233.w, 0f);
                                    let _e5238 = dyn_diff;
                                    let _e5239 = lcol;
                                    let _e5240 = ndl_l;
                                    dyn_diff = (_e5238 + (_e5239 * _e5240));
                                    if !(kMobileFast) {
                                        {
                                            let _e5244 = L;
                                            let _e5245 = view;
                                            let _e5246 = safe_half_vec(_e5244, _e5245);
                                            H_l = _e5246;
                                            let _e5248 = n_6;
                                            let _e5249 = H_l;
                                            nh_l = clamp(dot(_e5248, _e5249), 0f, 1f);
                                            let _e5255 = dyn_spec_coat;
                                            let _e5256 = lcol;
                                            let _e5257 = nh_l;
                                            let _e5258 = dyn_coat_alpha;
                                            let _e5259 = ggx_d(_e5257, _e5258);
                                            let _e5264 = ndl_l;
                                            let _e5266 = spec_s;
                                            dyn_spec_coat = (_e5255 + (((_e5256 * f32((_e5259 * 0.045f))) * _e5264) * _e5266));
                                            let _e5269 = dyn_spec_std;
                                            let _e5270 = lcol;
                                            let _e5271 = nh_l;
                                            let _e5272 = std_pow;
                                            let _e5273 = safe_spec_pow(_e5271, _e5272);
                                            let _e5276 = std_pow;
                                            let _e5282 = ndl_l;
                                            let _e5284 = gloss;
                                            let _e5286 = spec_s;
                                            dyn_spec_std = (_e5269 + (((((_e5270 * f32(_e5273)) * ((_e5276 + 8f) * 0.035f)) * _e5282) * _e5284) * _e5286));
                                        }
                                    }
                                }
                                continuing {
                                    let _e5111 = i_4;
                                    i_4 = (_e5111 + 1i);
                                }
                            }
                            let _e5289 = diffuse_light;
                            let _e5290 = dyn_diff;
                            diffuse_light = (_e5289 + _e5290);
                        }
                    }
                    let _e5292 = sun_col_1;
                    direct_col = _e5292;
                    let _e5293 = klass;
                    let _e5295 = submat;
                    if ((_e5293 == kChrome) && (_e5295 != 24u)) {
                        local_154 = 0.5f;
                    } else {
                        local_154 = 0.3f;
                    }
                    let _e5302 = local_154;
                    damp = _e5302;
                    let _e5304 = occlusion;
                    let _e5305 = damp;
                    let _e5307 = lit_2;
                    let _e5308 = sun_hemi;
                    occ_refl = (_e5304 * mix(_e5305, 1f, (_e5307 * _e5308)));
                }
            } else {
                {
                    let _e5312 = frame;
                    fill = normalize(_e5312.fill_light.xyz);
                    let _e5317 = n_6;
                    let _e5319 = env(_e5317, 6f);
                    let _e5320 = frame;
                    let _e5324 = occlusion;
                    let _e5326 = frame;
                    let _e5329 = ndl;
                    let _e5333 = occlusion;
                    let _e5336 = frame;
                    let _e5339 = n_6;
                    let _e5340 = fill;
                    let _e5345 = occlusion;
                    let _e5348 = frame;
                    diffuse_light = (((_e5319 * _e5320.tint_light.xyz) * _e5324) + ((((_e5326.key_light.w * _e5329) * mix(0.5f, 1f, _e5333)) + ((_e5336.fill_light.w * max(dot(_e5339, _e5340), 0f)) * _e5345)) * _e5348.tint_light.xyz));
                    let _e5353 = frame;
                    let _e5356 = frame;
                    direct_col = (_e5353.key_light.w * _e5356.tint_light.xyz);
                }
            }
            let _e5363 = flags;
            if ((kCarPassMode == 0i) && ((_e5363 & kFlagMirror) != 0u)) {
                {
                    let _e5368 = frame;
                    let _e5373 = draw;
                    let _e5379 = draw;
                    if (((_e5368.shadow_far_bias.w > 0.5f) && (_e5373.uv1_.y > 0f)) && (_e5379.uv1_.w > 0f)) {
                        {
                            let _e5389 = submat;
                            if (_e5389 == 10u) {
                                {
                                    u_lo = 0.004f;
                                    u_hi = 0.329f;
                                }
                            } else {
                                let _e5394 = submat;
                                if (_e5394 == 12u) {
                                    {
                                        u_lo = 0.671f;
                                        u_hi = 0.996f;
                                    }
                                }
                            }
                            let _e5399 = draw;
                            mir_mode = u32((max(_e5399.params.w, 0f) + 0.5f));
                            let _e5412 = mir_mode;
                            if ((_e5412 & 1u) != 0u) {
                                {
                                    let _e5417 = v_uv0_1;
                                    let _e5419 = draw;
                                    let _e5423 = draw;
                                    u_loc = clamp(((_e5417.x - _e5419.uv1_.x) * _e5423.uv1_.y), 0f, 1f);
                                    let _e5430 = mir_mode;
                                    if ((_e5430 & 2u) != 0u) {
                                        let _e5436 = u_loc;
                                        u_loc = (1f - _e5436);
                                    }
                                    let _e5438 = v_uv0_1;
                                    let _e5440 = draw;
                                    let _e5444 = draw;
                                    v_loc = clamp(((_e5438.y - _e5440.uv1_.z) * _e5444.uv1_.w), 0f, 1f);
                                    let _e5451 = mir_mode;
                                    if ((_e5451 & 4u) != 0u) {
                                        let _e5457 = v_loc;
                                        v_loc = (1f - _e5457);
                                    }
                                }
                            } else {
                                {
                                    let _e5459 = v_position_1;
                                    let _e5461 = draw;
                                    let _e5465 = draw;
                                    u_loc = clamp(((_e5459.x - _e5461.uv1_.x) * _e5465.uv1_.y), 0f, 1f);
                                    let _e5473 = v_position_1;
                                    let _e5475 = draw;
                                    let _e5479 = draw;
                                    v_loc = clamp((1f - ((_e5473.y - _e5475.uv1_.z) * _e5479.uv1_.w)), 0f, 1f);
                                }
                            }
                            let _e5487 = u_lo;
                            let _e5488 = u_hi;
                            let _e5490 = u_loc;
                            let _e5493 = v_loc;
                            muv_3 = vec2<f32>(mix(_e5487, _e5488, (1f - _e5490)), clamp(_e5493, 0.01f, 0.99f));
                            let _e5499 = muv_3;
                            let _e5500 = textureSample(mirror_map_tex, mirror_map_smp, _e5499);
                            colour_2 = (_e5500.xyz * 0.92f);
                        }
                    } else {
                        {
                            let _e5504 = r;
                            let _e5506 = env(_e5504, 0.25f);
                            colour_2 = (_e5506 * 0.85f);
                        }
                    }
                    alpha_2 = 1f;
                }
            } else {
                let _e5510 = kIsGlassAdd;
                let _e5511 = kIsGlassBlend;
                let _e5515 = klass;
                if (_e5510 || ((_e5511 || (kCarPassMode == 0i)) && (_e5515 == kGlass))) {
                    {
                        let _e5519 = kIsGlassAdd;
                        let _e5520 = flags;
                        let _e5524 = submat;
                        if (_e5519 || (((_e5520 & kFlagCover) != 0u) && (_e5524 == 8u))) {
                            {
                                let _e5529 = occlusion;
                                let _e5532 = lit_2;
                                let _e5533 = sun_hemi;
                                cov_occ = (_e5529 * mix(0.24f, 1f, (_e5532 * _e5533)));
                                let _e5538 = r;
                                let _e5539 = geom_spec_var;
                                let _e5546 = env(_e5538, clamp((f32(_e5539) * 8f), 0f, 3f));
                                let _e5547 = frame;
                                let _e5551 = cov_occ;
                                cov_refl = ((_e5546 * _e5547.reflect_tint.xyz) * _e5551);
                                let _e5555 = geom_spec_var;
                                let _e5556 = spec_aa_power(128f, _e5555);
                                cov_p = _e5556;
                                let _e5558 = cov_p;
                                cov_e = clamp(((_e5558 + 2f) / 130f), 0.3f, 1f);
                                let _e5567 = direct_col;
                                let _e5568 = nh_3;
                                let _e5569 = cov_p;
                                let _e5570 = safe_spec_pow(_e5568, _e5569);
                                let _e5571 = cov_e;
                                let _e5577 = ndl;
                                let _e5579 = lit_2;
                                let _e5581 = dyn_spec_coat;
                                cov_spec = (((((_e5567 * f32((_e5570 * _e5571))) * 1.4f) * _e5577) * _e5579) + (_e5581 * 0.65f));
                                let _e5586 = flags;
                                let _e5590 = draw;
                                if (((_e5586 & kFlagSlot1_) != 0u) && (_e5590.params.w > 0.01f)) {
                                    {
                                        let _e5603 = nv;
                                        F_cov = clamp((0.038f + (0.8177f * pow((1f - _e5603), 5f))), 0.038f, 0.9f);
                                        let _e5613 = draw_tint;
                                        if (_e5613.w > 0.01f) {
                                            let _e5617 = draw_tint;
                                            local_155 = _e5617.w;
                                        } else {
                                            local_155 = 0.7f;
                                        }
                                        let _e5621 = local_155;
                                        lens_ps = _e5621;
                                        let _e5623 = t1_;
                                        let _e5625 = lens_ps;
                                        let _e5627 = diffuse_light;
                                        lens_diff = (((_e5623.xyz * _e5625) * _e5627) * 0.15f);
                                        let _e5635 = flags;
                                        if ((_e5635 & kFlagLampEmissive) != 0u) {
                                            {
                                                let _e5639 = t1_;
                                                let _e5641 = t1_;
                                                let _e5643 = t1_;
                                                peak_1 = max(_e5639.x, max(_e5641.y, _e5643.z));
                                                let _e5652 = peak_1;
                                                lens_detail_1 = mix(0.65f, 1.3f, smoothstep(0.02f, 0.6f, _e5652));
                                                let _e5658 = nv;
                                                ang_1 = (0.65f + (0.35f * pow(_e5658, 0.85f)));
                                                let _e5666 = frame;
                                                cov_hdr_gain = mix(1.85f, 3.15f, clamp(_e5666.sky_color.w, 0f, 1f));
                                                let _e5674 = draw_tint;
                                                let _e5676 = lens_detail_1;
                                                let _e5678 = ang_1;
                                                if kLinearOut {
                                                    let _e5680 = cov_hdr_gain;
                                                    local_156 = _e5680;
                                                } else {
                                                    local_156 = 0.95f;
                                                }
                                                let _e5683 = local_156;
                                                cov_emit = (((_e5674.xyz * _e5676) * _e5678) * _e5683);
                                            }
                                        }
                                        let _e5685 = lens_diff;
                                        let _e5686 = F_cov;
                                        let _e5687 = cov_refl;
                                        let _e5690 = cov_spec;
                                        let _e5692 = cov_emit;
                                        colour_2 = (((_e5685 + (_e5686 * _e5687)) + _e5690) + _e5692);
                                    }
                                } else {
                                    {
                                        let _e5694 = draw_tint;
                                        let _e5698 = draw_tint;
                                        is_red_2 = ((_e5694.x > 0.15f) && (_e5698.y < 0.05f));
                                        let _e5704 = draw_tint;
                                        let _e5708 = draw_tint;
                                        let _e5713 = draw_tint;
                                        is_amber_2 = (((_e5704.x > 0.35f) && (_e5708.y > 0.1f)) && (_e5713.z < 0.05f));
                                        let _e5722 = nv;
                                        F_cov_1 = mix(0.1f, 0.4f, pow((1f - _e5722), 5f));
                                        let _e5728 = is_red_2;
                                        if _e5728 {
                                            let _e5733 = diffuse_light;
                                            local_158 = (vec3<f32>(0.032f, 0.001f, 0.001f) * _e5733);
                                        } else {
                                            let _e5735 = is_amber_2;
                                            if _e5735 {
                                                let _e5740 = diffuse_light;
                                                local_157 = (vec3<f32>(0.095f, 0.036f, 0.003f) * _e5740);
                                            } else {
                                                local_157 = vec3(0f);
                                            }
                                            let _e5745 = local_157;
                                            local_158 = _e5745;
                                        }
                                        let _e5747 = local_158;
                                        lens_diff_1 = _e5747;
                                        let _e5749 = lens_diff_1;
                                        let _e5750 = F_cov_1;
                                        let _e5751 = cov_refl;
                                        let _e5754 = cov_spec;
                                        colour_2 = ((_e5749 + (_e5750 * _e5751)) + _e5754);
                                    }
                                }
                                alpha_2 = 1f;
                            }
                        } else {
                            let _e5757 = submat;
                            if (_e5757 == 6u) {
                                {
                                    let _e5760 = base;
                                    let _e5761 = diffuse_light;
                                    colour_2 = (_e5760 * (_e5761 + vec3(0.02f)));
                                }
                            } else {
                                {
                                    let _e5766 = frame;
                                    let _e5771 = flags;
                                    cockpit_interior_glass_1 = ((_e5766.shadow_bias.y > 0.5f) && ((_e5771 & kFlagInstanced) == 0u));
                                    let _e5777 = cockpit_interior_glass_1;
                                    let _e5779 = frame;
                                    drive_ext_glass = (!(_e5777) && (kDriveMode || (_e5779.drive.w > 0.5f)));
                                    let _e5788 = nv;
                                    omv_g = clamp((1f - _e5788), 0f, 1f);
                                    let _e5794 = omv_g;
                                    let _e5795 = omv_g;
                                    omv_g2_ = (_e5794 * _e5795);
                                    let _e5798 = cockpit_interior_glass_1;
                                    if _e5798 {
                                        if kMobileFast {
                                            let _e5801 = omv_g2_;
                                            let _e5802 = omv_g2_;
                                            local_159 = (_e5801 * _e5802);
                                        } else {
                                            let _e5804 = omv_g;
                                            local_159 = pow(_e5804, 4.35f);
                                        }
                                        let _e5808 = local_159;
                                        local_161 = clamp((0.047f + (0.7f * _e5808)), 0.047f, 0.92f);
                                    } else {
                                        if kMobileFast {
                                            let _e5816 = omv_g2_;
                                            let _e5817 = omv_g;
                                            local_160 = (_e5816 * _e5817);
                                        } else {
                                            let _e5819 = omv_g;
                                            local_160 = pow(_e5819, 3.2f);
                                        }
                                        let _e5823 = local_160;
                                        local_161 = clamp((0.115f + (0.78f * _e5823)), 0.115f, 0.88f);
                                    }
                                    let _e5830 = local_161;
                                    F_glass = _e5830;
                                    let _e5832 = cockpit_interior_glass_1;
                                    if _e5832 {
                                        local_162 = 1f;
                                    } else {
                                        let _e5834 = frame;
                                        local_162 = clamp(_e5834.mat_car_scales.w, 0.5f, 1.6f);
                                    }
                                    let _e5841 = local_162;
                                    glass_spec_s = _e5841;
                                    let _e5843 = cockpit_interior_glass_1;
                                    if _e5843 {
                                        local_164 = 0.18f;
                                    } else {
                                        let _e5845 = drive_ext_glass;
                                        if _e5845 {
                                            local_163 = 1.05f;
                                        } else {
                                            local_163 = 0.82f;
                                        }
                                        let _e5849 = local_163;
                                        local_164 = _e5849;
                                    }
                                    let _e5851 = local_164;
                                    let _e5853 = glass_spec_s;
                                    glass_refl_damp = (_e5851 * mix(1f, _e5853, 0.5f));
                                    let _e5858 = r;
                                    let _e5859 = geom_spec_var;
                                    let _e5866 = env(_e5858, clamp((f32(_e5859) * 8f), 0f, 3f));
                                    raw_glass_env = _e5866;
                                    let _e5868 = drive_ext_glass;
                                    if _e5868 {
                                        {
                                            let _e5869 = raw_glass_env;
                                            let _e5872 = raw_glass_env;
                                            raw_glass_env = (_e5869 / (vec3(1f) + (_e5872 * 0.04f)));
                                        }
                                    }
                                    let _e5879 = occlusion;
                                    let _e5883 = lit_2;
                                    glass_occ = (mix(0.8f, 1f, _e5879) * mix(0.82f, 1f, _e5883));
                                    let _e5887 = raw_glass_env;
                                    let _e5888 = frame;
                                    let _e5892 = glass_occ;
                                    let _e5895 = glass_crack_vein;
                                    let _e5900 = glass_refl_damp;
                                    glass_refl = ((((_e5887 * _e5888.reflect_tint.xyz) * _e5892) * (1f - (_e5895 * 0.55f))) * _e5900);
                                    let _e5904 = geom_spec_var;
                                    let _e5905 = spec_aa_power(280f, _e5904);
                                    glass_p = _e5905;
                                    let _e5907 = glass_p;
                                    glass_e = clamp(((_e5907 + 2f) / 282f), 0.25f, 1f);
                                    let _e5916 = direct_col;
                                    let _e5917 = nh_3;
                                    let _e5918 = glass_p;
                                    let _e5919 = safe_spec_pow(_e5917, _e5918);
                                    let _e5920 = glass_e;
                                    let _e5926 = ndl;
                                    let _e5928 = lit_2;
                                    let _e5931 = glass_crack_vein;
                                    let _e5936 = cockpit_interior_glass_1;
                                    if _e5936 {
                                        local_165 = 0.35f;
                                    } else {
                                        let _e5938 = glass_spec_s;
                                        local_165 = _e5938;
                                    }
                                    let _e5940 = local_165;
                                    sun_glass_spec = ((((((_e5916 * f32((_e5919 * _e5920))) * 0.45f) * _e5926) * _e5928) * (1f - (_e5931 * 0.6f))) * _e5940);
                                    let _e5943 = sun_glass_spec;
                                    let _e5944 = dyn_spec_coat;
                                    let _e5946 = glass_crack_vein;
                                    glass_spec = (_e5943 + (_e5944 * (1f - (_e5946 * 0.5f))));
                                    let _e5957 = diffuse_light;
                                    let _e5958 = direct_col;
                                    let _e5963 = glass_crack_vein;
                                    crack_scatter = (((vec3<f32>(0.48f, 0.56f, 0.54f) * (_e5957 + (_e5958 * 0.25f))) * _e5963) * 0.42f);
                                    if kLinearOut {
                                        let _e5968 = alpha_2;
                                        local_166 = _e5968;
                                    } else {
                                        let _e5969 = alpha_2;
                                        local_166 = pow(clamp(_e5969, 0f, 1f), 2.2f);
                                    }
                                    let _e5976 = local_166;
                                    glass_premul = _e5976;
                                    let _e5978 = base;
                                    let _e5979 = diffuse_light;
                                    let _e5981 = glass_premul;
                                    let _e5983 = F_glass;
                                    let _e5984 = glass_refl;
                                    let _e5987 = glass_spec;
                                    let _e5989 = crack_scatter;
                                    let _e5991 = emissive;
                                    colour_2 = ((((((_e5978 * _e5979) * _e5981) + (_e5983 * _e5984)) + _e5987) + _e5989) + _e5991);
                                    let _e5993 = alpha_2;
                                    let _e5994 = F_glass;
                                    let _e5995 = cockpit_interior_glass_1;
                                    if _e5995 {
                                        local_167 = 0.18f;
                                    } else {
                                        local_167 = 0.16f;
                                    }
                                    let _e5999 = local_167;
                                    alpha_2 = clamp((_e5993 + (_e5994 * _e5999)), 0f, 0.88f);
                                }
                            }
                        }
                    }
                } else {
                    let _e6005 = kAllowOpaqueMats;
                    let _e6006 = is_clearcoat;
                    if (_e6005 && _e6006) {
                        {
                            let _e6008 = coat_uses_smooth_normal;
                            if _e6008 {
                                let _e6009 = n_smooth;
                                local_168 = _e6009;
                            } else {
                                let _e6010 = n_6;
                                local_168 = _e6010;
                            }
                            let _e6012 = local_168;
                            n_coat = _e6012;
                            let _e6016 = kIsInstPass;
                            let _e6019 = coat_uses_smooth_normal;
                            let _e6022 = frame;
                            let _e6028 = eye_dist;
                            let _e6032 = coat_mask;
                            if ((((((kEnableCarDetail && !(kEnvProbe)) && !(_e6016)) && !(_e6019)) && (_e6022.phase_b_params.x > 0.5f)) && (_e6028 < 4f)) && (_e6032 > 0.05f)) {
                                {
                                    let _e6039 = eye_dist;
                                    let _e6042 = coat_mask;
                                    peel_fade = ((1f - smoothstep(1.8f, 4f, _e6039)) * _e6042);
                                    let _e6045 = n_6;
                                    an_p = abs(_e6045);
                                    let _e6048 = an_p;
                                    let _e6050 = an_p;
                                    let _e6053 = an_p;
                                    let _e6055 = an_p;
                                    if ((_e6048.y >= _e6050.x) && (_e6053.y >= _e6055.z)) {
                                        let _e6059 = v_local_pos_1;
                                        local_170 = _e6059.xz;
                                    } else {
                                        let _e6061 = an_p;
                                        let _e6063 = an_p;
                                        if (_e6061.x >= _e6063.z) {
                                            let _e6066 = v_local_pos_1;
                                            local_169 = _e6066.zy;
                                        } else {
                                            let _e6068 = v_local_pos_1;
                                            local_169 = _e6068.xy;
                                        }
                                        let _e6071 = local_169;
                                        local_170 = _e6071;
                                    }
                                    let _e6073 = local_170;
                                    puv = _e6073;
                                    let _e6075 = puv;
                                    gp_1 = (_e6075 * 115f);
                                    let _e6079 = gp_1;
                                    let _e6080 = vnoise(_e6079);
                                    p0_ = _e6080;
                                    let _e6082 = gp_1;
                                    let _e6087 = vnoise((_e6082 + vec2<f32>(0.35f, 0f)));
                                    let _e6088 = p0_;
                                    let _e6090 = gp_1;
                                    let _e6095 = vnoise((_e6090 + vec2<f32>(0f, 0.35f)));
                                    let _e6096 = p0_;
                                    g_peel = vec2<f32>((_e6087 - _e6088), (_e6095 - _e6096));
                                    let _e6100 = n_6;
                                    let _e6101 = T_frame;
                                    let _e6102 = g_peel;
                                    let _e6105 = B_frame;
                                    let _e6106 = g_peel;
                                    let _e6111 = peel_fade;
                                    n_coat = normalize((_e6100 + (((_e6101 * _e6102.x) + (_e6105 * _e6106.y)) * (0.045f * _e6111))));
                                }
                            }
                            let _e6116 = view;
                            let _e6118 = n_coat;
                            r_coat = reflect(-(_e6116), _e6118);
                            let _e6121 = n_coat;
                            let _e6122 = view;
                            nv_c = clamp(dot(_e6121, _e6122), 0f, 1f);
                            let _e6128 = n_coat;
                            let _e6129 = key;
                            nl_c = clamp(dot(_e6128, _e6129), 0f, 1f);
                            let _e6135 = n_coat;
                            let _e6136 = h_6;
                            nh_c = clamp(dot(_e6135, _e6136), 0f, 1f);
                            let _e6142 = kIsInstPass;
                            let _e6143 = flags;
                            is_inst = (_e6142 || ((_e6143 & kFlagInstanced) != 0u));
                            let _e6155 = klass;
                            if (_e6155 == kCarbon) {
                                {
                                    p_fidx = 1.95f;
                                    let _e6158 = submat;
                                    if (_e6158 == 25u) {
                                        local_171 = 0.25f;
                                    } else {
                                        local_171 = 0.85f;
                                    }
                                    let _e6164 = local_171;
                                    p_fscl = _e6164;
                                    p_cube = 1f;
                                }
                            } else {
                                let _e6166 = is_inst;
                                if !(_e6166) {
                                    {
                                        let _e6168 = frame;
                                        p_fidx = clamp(_e6168.paint_shader_a.x, 1f, 5f);
                                        let _e6174 = frame;
                                        p_fscl = clamp(_e6174.paint_shader_a.y, 0f, 1.5f);
                                        let _e6180 = frame;
                                        p_cube = clamp(_e6180.paint_shader_a.z, 0f, 2f);
                                    }
                                }
                            }
                            let _e6186 = klass;
                            let _e6188 = p_fidx;
                            let _e6191 = p_fscl;
                            is_factory_matte = ((_e6186 != kCarbon) && ((_e6188 <= 1.25f) && (_e6191 <= 0.3f)));
                            let _e6196 = p_fidx;
                            let _e6199 = p_fidx;
                            f0_ratio = ((_e6196 - 1f) / (_e6199 + 1f));
                            let _e6204 = f0_ratio;
                            let _e6205 = f0_ratio;
                            let _e6207 = is_factory_matte;
                            if _e6207 {
                                local_172 = 0.004f;
                            } else {
                                local_172 = 0.038f;
                            }
                            let _e6211 = local_172;
                            F0_coat = clamp((_e6204 * _e6205), _e6211, 0.35f);
                            let _e6216 = nv_c;
                            omv_c = (1f - _e6216);
                            let _e6219 = omv_c;
                            let _e6220 = omv_c;
                            omv_c2_ = (_e6219 * _e6220);
                            let _e6224 = nl_c;
                            oml_c = (1f - _e6224);
                            let _e6227 = oml_c;
                            let _e6228 = oml_c;
                            oml_c2_ = (_e6227 * _e6228);
                            let _e6232 = is_factory_matte;
                            let _e6235 = frame;
                            if ((!(kMobileFast) && !(_e6232)) && (kDriveMode || (_e6235.drive.w > 0.5f))) {
                                let _e6242 = omv_c;
                                local_173 = pow(max(_e6242, 0f), 4.5f);
                            } else {
                                let _e6247 = omv_c2_;
                                let _e6248 = omv_c2_;
                                let _e6250 = omv_c;
                                local_173 = ((_e6247 * _e6248) * _e6250);
                            }
                            let _e6253 = local_173;
                            coat_fres_v = _e6253;
                            let _e6255 = F0_coat;
                            let _e6257 = F0_coat;
                            let _e6259 = p_fscl;
                            let _e6261 = coat_fres_v;
                            let _e6264 = F0_coat;
                            let _e6267 = coat_mask;
                            F_coat_v = (clamp((_e6255 + (((1f - _e6257) * _e6259) * _e6261)), _e6264, 0.9f) * _e6267);
                            let _e6270 = F0_coat;
                            let _e6272 = F0_coat;
                            let _e6274 = p_fscl;
                            let _e6276 = oml_c2_;
                            let _e6277 = oml_c2_;
                            let _e6279 = oml_c;
                            let _e6283 = F0_coat;
                            let _e6286 = coat_mask;
                            F_coat_l = (clamp((_e6270 + (((1f - _e6272) * _e6274) * ((_e6276 * _e6277) * _e6279))), _e6283, 0.9f) * _e6286);
                            let _e6291 = n_coat;
                            let _e6292 = up_3;
                            up_coat = smoothstep(0f, 0.6f, dot(_e6291, _e6292));
                            let _e6296 = klass;
                            let _e6298 = is_factory_matte;
                            if ((_e6296 == kPaint) && !(_e6298)) {
                                let _e6301 = frame;
                                local_174 = clamp(_e6301.mat_car_scales.x, 0.4f, 1.8f);
                            } else {
                                local_174 = 1f;
                            }
                            let _e6309 = local_174;
                            mat_cc_scale = _e6309;
                            let _e6311 = frame;
                            if (kDriveMode || (_e6311.drive.w > 0.5f)) {
                                let _e6319 = up_coat;
                                local_175 = mix(0.38f, 1.32f, _e6319);
                            } else {
                                local_175 = 0.72f;
                            }
                            let _e6323 = local_175;
                            let _e6324 = is_factory_matte;
                            if _e6324 {
                                let _e6327 = p_fscl;
                                local_176 = mix(0.18f, 0.65f, clamp((_e6327 / 0.3f), 0f, 1f));
                            } else {
                                local_176 = 1f;
                            }
                            let _e6336 = local_176;
                            let _e6338 = mat_cc_scale;
                            coat_env_scale = ((_e6323 * _e6336) * _e6338);
                            let _e6341 = is_factory_matte;
                            if _e6341 {
                                local_178 = 3.8f;
                            } else {
                                let _e6343 = klass;
                                let _e6345 = submat;
                                if ((_e6343 == kCarbon) && (_e6345 == 25u)) {
                                    local_177 = 2.2f;
                                } else {
                                    local_177 = 0.2f;
                                }
                                let _e6352 = local_177;
                                local_178 = _e6352;
                            }
                            let _e6354 = local_178;
                            let _e6355 = geom_spec_var;
                            coat_env_lod = clamp((_e6354 + (f32(_e6355) * 10f)), 0f, 5.5f);
                            let _e6364 = is_inst;
                            let _e6366 = eye_dist;
                            if ((kMobileFast && _e6364) && (_e6366 > 75f)) {
                                let _e6370 = frame;
                                let _e6373 = frame;
                                let _e6378 = up_coat;
                                let _e6383 = occ_refl;
                                let _e6385 = coat_env_scale;
                                local_179 = ((mix(_e6370.ground_color.xyz, _e6373.sky_color.xyz, vec3((0.35f + (0.65f * _e6378)))) * _e6383) * _e6385);
                            } else {
                                let _e6387 = r_coat;
                                let _e6388 = coat_env_lod;
                                let _e6389 = env(_e6387, _e6388);
                                let _e6390 = frame;
                                let _e6394 = occ_refl;
                                let _e6396 = coat_env_scale;
                                local_179 = (((_e6389 * _e6390.reflect_tint.xyz) * _e6394) * _e6396);
                            }
                            let _e6399 = local_179;
                            coat_refl = _e6399;
                            let _e6401 = is_factory_matte;
                            if _e6401 {
                                local_181 = 0.32f;
                            } else {
                                let _e6403 = klass;
                                let _e6405 = submat;
                                if ((_e6403 == kCarbon) && (_e6405 == 25u)) {
                                    local_180 = 0.16f;
                                } else {
                                    local_180 = 0.065f;
                                }
                                let _e6412 = local_180;
                                local_181 = _e6412;
                            }
                            let _e6414 = local_181;
                            coat_rough = _e6414;
                            let _e6416 = coat_rough;
                            let _e6417 = coat_rough;
                            let _e6419 = geom_spec_var;
                            coat_rough_aa = sqrt(clamp(((_e6416 * _e6417) + _e6419), 0.0001f, 0.92f));
                            let _e6426 = p_fscl;
                            let _e6427 = mat_cc_scale;
                            coat_spec_scale = clamp((_e6426 * _e6427), 0f, 1.5f);
                            let _e6433 = nh_c;
                            let _e6434 = coat_rough_aa;
                            let _e6435 = ggx_d(_e6433, _e6434);
                            let _e6439 = coat_spec_scale;
                            coat_ggx = ((f32(_e6435) * 0.022f) * _e6439);
                            let _e6444 = is_inst;
                            let _e6446 = klass;
                            let _e6449 = frame;
                            if ((!(_e6444) && (_e6446 != kCarbon)) && (_e6449.paint_shader_a.w > 0.001f)) {
                                {
                                    let _e6455 = frame;
                                    p1_raw = clamp(_e6455.paint_shader_d.z, 8f, 256f);
                                    let _e6462 = p1_raw;
                                    let _e6463 = geom_spec_var;
                                    let _e6464 = spec_aa_power(_e6462, _e6463);
                                    p1_aa = _e6464;
                                    let _e6466 = p1_aa;
                                    let _e6469 = p1_raw;
                                    p1_e = clamp(((_e6466 + 2f) / (_e6469 + 2f)), 0.3f, 1f);
                                    let _e6477 = nh_c;
                                    let _e6478 = p1_aa;
                                    let _e6479 = safe_spec_pow(_e6477, _e6478);
                                    let _e6480 = p1_e;
                                    let _e6483 = frame;
                                    xml_spec1_ = ((f32((_e6479 * _e6480)) * _e6483.paint_shader_a.w) * 0.35f);
                                }
                            }
                            let _e6489 = direct_col;
                            let _e6490 = coat_ggx;
                            let _e6491 = xml_spec1_;
                            let _e6494 = nl_c;
                            let _e6496 = lit_2;
                            let _e6498 = dyn_spec_coat;
                            let _e6499 = coat_spec_scale;
                            let _e6502 = coat_mask;
                            coat_spec = (((((_e6489 * (_e6490 + _e6491)) * _e6494) * _e6496) + (_e6498 * _e6499)) * _e6502);
                            let _e6506 = F_coat_v;
                            let _e6509 = F_coat_l;
                            base_atten_direct = ((1f - _e6506) * (1f - _e6509));
                            let _e6514 = F_coat_v;
                            base_atten_ibl = (1f - _e6514);
                            let _e6519 = frame;
                            let _e6525 = klass;
                            if ((kDriveMode || (_e6519.drive.w > 0.5f)) && (_e6525 == kPaint)) {
                                {
                                    let _e6532 = v_local_pos_1;
                                    lower_ao = mix(0.62f, 1f, smoothstep(0.05f, 0.78f, _e6532.y));
                                    let _e6539 = ndl;
                                    let _e6540 = lit_2;
                                    sun_face = mix(0.76f, 0.96f, clamp((_e6539 * _e6540), 0f, 1f));
                                    let _e6547 = sun_face;
                                    let _e6548 = lower_ao;
                                    paint_drive_atten = (_e6547 * _e6548);
                                }
                            }
                            let _e6550 = base;
                            let _e6551 = paint_scale;
                            let _e6553 = paint_drive_atten;
                            let _e6555 = diffuse_light;
                            let _e6557 = base_atten_ibl;
                            basecoat = ((((_e6550 * _e6551) * _e6553) * _e6555) * _e6557);
                            let _e6560 = paint_metallic;
                            if (_e6560 > 0.01f) {
                                {
                                    let _e6563 = coat_uses_smooth_normal;
                                    if (kMobileFast && !(_e6563)) {
                                        let _e6566 = coat_refl;
                                        let _e6567 = p_cube;
                                        let _e6568 = coat_env_scale;
                                        local_182 = (_e6566 * (_e6567 / max(_e6568, 0.05f)));
                                    } else {
                                        let _e6573 = r;
                                        let _e6575 = env(_e6573, 3.4f);
                                        let _e6576 = frame;
                                        let _e6580 = occ_refl;
                                        let _e6582 = p_cube;
                                        local_182 = (((_e6575 * _e6576.reflect_tint.xyz) * _e6580) * _e6582);
                                    }
                                    let _e6585 = local_182;
                                    met_cube = _e6585;
                                    let _e6587 = is_inst;
                                    if _e6587 {
                                        local_183 = vec4<f32>(3f, 12f, 2f, 4f);
                                    } else {
                                        let _e6593 = frame;
                                        local_183 = _e6593.paint_shader_b;
                                    }
                                    let _e6596 = local_183;
                                    ps_b = _e6596;
                                    let _e6598 = ps_b;
                                    s2_gain = clamp((_e6598.x / 7f), 0.25f, 2.2f);
                                    let _e6607 = ps_b;
                                    s2_alpha = clamp((sqrt((2f / max((_e6607.y + 2f), 3f))) * 0.52f), 0.14f, 0.45f);
                                    let _e6621 = s2_alpha;
                                    let _e6622 = s2_alpha;
                                    let _e6624 = geom_spec_var;
                                    s2_alpha_aa = sqrt(clamp(((_e6621 * _e6622) + (f32(_e6624) * 0.65f)), 0.0001f, 0.95f));
                                    let _e6634 = nh_3;
                                    let _e6635 = s2_alpha_aa;
                                    let _e6636 = ggx_d(_e6634, _e6635);
                                    let _e6640 = s2_gain;
                                    lobe_mid = ((f32(_e6636) * 0.15f) * _e6640);
                                    let _e6645 = is_inst;
                                    if !((kMobileFast && _e6645)) {
                                        {
                                            let _e6648 = ps_b;
                                            s3_gain = clamp((_e6648.z / 6f), 0.25f, 2.2f);
                                            let _e6657 = ps_b;
                                            s3_alpha = clamp((sqrt((2f / max((_e6657.w + 2f), 3f))) * 0.82f), 0.28f, 0.72f);
                                            let _e6671 = s3_alpha;
                                            let _e6672 = s3_alpha;
                                            let _e6674 = geom_spec_var;
                                            s3_alpha_aa = sqrt(clamp(((_e6671 * _e6672) + (f32(_e6674) * 0.5f)), 0.0001f, 0.95f));
                                            let _e6684 = nh_3;
                                            let _e6685 = s3_alpha_aa;
                                            let _e6686 = ggx_d(_e6684, _e6685);
                                            let _e6690 = s3_gain;
                                            lobe_broad = ((f32(_e6686) * 0.24f) * _e6690);
                                        }
                                    }
                                    let _e6692 = base;
                                    flake_tint = mix(_e6692, vec3(0.95f), vec3(0.35f));
                                    let _e6699 = basecoat;
                                    let _e6700 = base;
                                    let _e6701 = met_cube;
                                    let _e6704 = paint_drive_atten;
                                    let _e6707 = paint_metallic;
                                    let _e6709 = base_atten_ibl;
                                    basecoat = (_e6699 + ((((_e6700 * _e6701) * (0.36f * _e6704)) * _e6707) * _e6709));
                                    let _e6712 = basecoat;
                                    let _e6713 = base;
                                    let _e6714 = direct_col;
                                    let _e6716 = lobe_mid;
                                    let _e6717 = lobe_broad;
                                    let _e6720 = ndl;
                                    let _e6722 = lit_2;
                                    let _e6724 = paint_metallic;
                                    let _e6726 = base_atten_direct;
                                    basecoat = (_e6712 + ((((((_e6713 * _e6714) * (_e6716 + _e6717)) * _e6720) * _e6722) * _e6724) * _e6726));
                                    let _e6733 = is_inst;
                                    let _e6736 = flake_boost;
                                    if ((((kEnableCarDetail && !(kEnvProbe)) && !(kMobileFast)) && !(_e6733)) && (_e6736 > 0.01f)) {
                                        {
                                            let _e6740 = v_local_pos_1;
                                            let _e6741 = n_6;
                                            let _e6742 = h_6;
                                            let _e6743 = T_frame;
                                            let _e6744 = B_frame;
                                            let _e6746 = frame;
                                            let _e6749 = eval_multiscale_flake(_e6740, _e6741, _e6742, _e6743, _e6744, 220f, _e6746.phase_b_params.x);
                                            glint = _e6749;
                                            let _e6751 = basecoat;
                                            let _e6752 = flake_tint;
                                            let _e6753 = direct_col;
                                            let _e6755 = glint;
                                            let _e6757 = flake_boost;
                                            let _e6758 = frame;
                                            let _e6766 = ndl;
                                            let _e6768 = lit_2;
                                            let _e6770 = paint_metallic;
                                            let _e6772 = base_atten_direct;
                                            basecoat = (_e6751 + (((((((_e6752 * _e6753) * _e6755) * (_e6757 * clamp(_e6758.mat_car_scales.y, 0f, 2.5f))) * _e6766) * _e6768) * _e6770) * _e6772));
                                        }
                                    }
                                }
                            }
                            let _e6775 = basecoat;
                            let _e6776 = F_coat_v;
                            let _e6777 = coat_refl;
                            let _e6780 = coat_spec;
                            let _e6782 = emissive;
                            colour_2 = (((_e6775 + (_e6776 * _e6777)) + _e6780) + _e6782);
                        }
                    } else {
                        let _e6784 = kAllowOpaqueMats;
                        let _e6785 = kIsInstPass;
                        let _e6789 = klass;
                        let _e6792 = submat;
                        let _e6795 = submat;
                        if (((_e6784 && !((kMobileFast && _e6785))) && (_e6789 == kRim)) && ((_e6792 == 3u) || (_e6795 == 13u))) {
                            {
                                let _e6800 = v_hub_radial_1;
                                let _e6801 = n_6;
                                let _e6802 = v_hub_radial_1;
                                let _e6803 = n_6;
                                rad_v = (_e6800 - (_e6801 * dot(_e6802, _e6803)));
                                let _e6808 = rad_v;
                                rlen = length(_e6808);
                                let _e6811 = rlen;
                                if (_e6811 > 0.0001f) {
                                    let _e6814 = rad_v;
                                    let _e6815 = rlen;
                                    local_184 = (_e6814 / vec3(_e6815));
                                } else {
                                    let _e6818 = T_frame;
                                    local_184 = _e6818;
                                }
                                let _e6820 = local_184;
                                R_axis = _e6820;
                                let _e6822 = n_6;
                                let _e6823 = R_axis;
                                T_axis = normalize(cross(_e6822, _e6823));
                                let _e6830 = geom_spec_var;
                                rotor_at = sqrt(clamp((0.0081f + _e6830), 0.0001f, 0.95f));
                                let _e6840 = geom_spec_var;
                                rotor_ab = sqrt(clamp((0.20249999f + _e6840), 0.0001f, 0.95f));
                                let _e6847 = n_6;
                                let _e6848 = h_6;
                                let _e6849 = T_axis;
                                let _e6850 = R_axis;
                                let _e6851 = rotor_at;
                                let _e6852 = rotor_ab;
                                let _e6853 = aniso_ggx_d(_e6847, _e6848, _e6849, _e6850, _e6851, _e6852);
                                d_aniso = f32(_e6853);
                                let _e6858 = base;
                                let _e6861 = metal;
                                rotor_f0_ = mix(vec3(0.04f), (_e6858 * 1.15f), vec3(_e6861));
                                let _e6866 = nv;
                                omv_rot = (1f - _e6866);
                                let _e6869 = omv_rot;
                                let _e6870 = omv_rot;
                                omv_rot2_ = (_e6869 * _e6870);
                                let _e6873 = rotor_f0_;
                                let _e6876 = rotor_f0_;
                                let _e6878 = omv_rot2_;
                                let _e6879 = omv_rot2_;
                                let _e6881 = omv_rot;
                                rotor_f = (_e6873 + ((vec3(1f) - _e6876) * ((_e6878 * _e6879) * _e6881)));
                                let _e6886 = direct_col;
                                let _e6887 = rotor_f;
                                let _e6889 = d_aniso;
                                let _e6893 = ndl;
                                let _e6895 = lit_2;
                                let _e6897 = dyn_spec_std;
                                aniso_spec = (((((_e6886 * _e6887) * (_e6889 * 0.18f)) * _e6893) * _e6895) + (_e6897 * 0.45f));
                                let _e6905 = kIsInstPass;
                                if !(_e6905) {
                                    {
                                        let _e6909 = flags;
                                        if ((_e6909 & kFlagInstanced) == 0u) {
                                            {
                                                let _e6913 = v_local_pos_1;
                                                disc_r = length(_e6913.yz);
                                                let _e6917 = draw;
                                                let _e6922 = draw;
                                                if ((_e6917.params.w >= 0.08f) && (_e6922.params.w <= 0.3f)) {
                                                    let _e6928 = draw;
                                                    local_185 = _e6928.params.w;
                                                } else {
                                                    local_185 = 0.175f;
                                                }
                                                let _e6933 = local_185;
                                                rotor_r = _e6933;
                                                let _e6935 = rotor_r;
                                                let _e6938 = rotor_r;
                                                let _e6941 = disc_r;
                                                let _e6944 = rotor_r;
                                                let _e6947 = rotor_r;
                                                let _e6950 = disc_r;
                                                pad_ring = (smoothstep((_e6935 * 0.42f), (_e6938 * 0.64f), _e6941) * (1f - smoothstep((_e6944 * 0.94f), (_e6947 * 1.18f), _e6950)));
                                                let _e6955 = submat;
                                                let _e6958 = v_position_1;
                                                is_rear_rotor = ((_e6955 == 13u) || (_e6958.z > 0.15f));
                                                let _e6964 = frame;
                                                let _e6967 = frame;
                                                front_h = max(_e6964.dyn_light_meta.y, _e6967.phase_b_params.y);
                                                let _e6972 = frame;
                                                let _e6977 = frame;
                                                if ((_e6972.dyn_light_meta.y > 0.0001f) || (_e6977.dyn_light_meta.z > 0.0001f)) {
                                                    let _e6983 = frame;
                                                    local_186 = _e6983.dyn_light_meta.z;
                                                } else {
                                                    let _e6986 = frame;
                                                    local_186 = (_e6986.phase_b_params.y * 0.4286f);
                                                }
                                                let _e6992 = local_186;
                                                rear_h = _e6992;
                                                let _e6994 = is_rear_rotor;
                                                if _e6994 {
                                                    let _e6995 = rear_h;
                                                    local_187 = _e6995;
                                                } else {
                                                    let _e6996 = front_h;
                                                    local_187 = _e6996;
                                                }
                                                let _e6998 = local_187;
                                                rotor_heat = _e6998;
                                                let _e6999 = rotor_heat;
                                                let _e7000 = blackbody_rotor_rgb(_e6999);
                                                let _e7001 = pad_ring;
                                                let _e7003 = frame;
                                                thermal_glow = ((_e7000 * _e7001) * clamp(_e7003.track_road_rotor.w, 0f, 2.5f));
                                            }
                                        }
                                    }
                                }
                                let _e7010 = r;
                                let _e7012 = gloss;
                                let _e7016 = env(_e7010, ((1f - _e7012) * 6f));
                                let _e7017 = frame;
                                let _e7021 = occ_refl;
                                reflection = ((_e7016 * _e7017.reflect_tint.xyz) * _e7021);
                                let _e7024 = base;
                                let _e7026 = metal;
                                let _e7029 = diffuse_light;
                                let _e7031 = rotor_f;
                                let _e7032 = reflection;
                                let _e7037 = aniso_spec;
                                let _e7039 = thermal_glow;
                                let _e7041 = emissive;
                                colour_2 = ((((((_e7024 * (1f - _e7026)) * _e7029) + ((_e7031 * _e7032) * 0.85f)) + _e7037) + _e7039) + _e7041);
                            }
                        } else {
                            {
                                let _e7044 = nv;
                                omv_std = (1f - _e7044);
                                let _e7047 = omv_std;
                                let _e7048 = omv_std;
                                omv_std2_ = (_e7047 * _e7048);
                                let _e7051 = reflectivity;
                                let _e7052 = gloss;
                                let _e7053 = reflectivity;
                                let _e7055 = reflectivity;
                                let _e7057 = omv_std2_;
                                let _e7058 = omv_std2_;
                                let _e7060 = omv_std;
                                fresnel = (_e7051 + ((max(_e7052, _e7053) - _e7055) * ((_e7057 * _e7058) * _e7060)));
                                let _e7065 = fresnel;
                                let _e7067 = base;
                                let _e7070 = fresnel;
                                let _e7073 = metal;
                                specular_colour = mix(vec3(_e7065), (_e7067 * mix(0.5f, 1f, _e7070)), vec3(_e7073));
                                let _e7079 = gloss;
                                let _e7080 = gloss;
                                env_gain = mix(0.12f, 1f, (_e7079 * _e7080));
                                let _e7084 = klass;
                                if (_e7084 == kInterior) {
                                    {
                                        let _e7086 = submat;
                                        if (_e7086 == 23u) {
                                            local_190 = 0f;
                                        } else {
                                            let _e7090 = submat;
                                            if (_e7090 == 19u) {
                                                local_189 = 0.18f;
                                            } else {
                                                let _e7094 = submat;
                                                if (_e7094 == 5u) {
                                                    local_188 = 0.1f;
                                                } else {
                                                    local_188 = 0.02f;
                                                }
                                                let _e7100 = local_188;
                                                local_189 = _e7100;
                                            }
                                            let _e7102 = local_189;
                                            local_190 = _e7102;
                                        }
                                        let _e7104 = local_190;
                                        env_gain = _e7104;
                                    }
                                } else {
                                    let _e7105 = klass;
                                    let _e7107 = submat;
                                    if ((_e7105 == kChrome) && (_e7107 == 24u)) {
                                        {
                                            env_gain = 0.3f;
                                        }
                                    } else {
                                        let _e7112 = is_matte_paint;
                                        let _e7113 = kIsInstPass;
                                        let _e7116 = flags;
                                        if ((_e7112 && !(_e7113)) && ((_e7116 & kFlagInstanced) == 0u)) {
                                            {
                                                let _e7121 = frame;
                                                env_gain = clamp((_e7121.paint_shader_a.z * 0.35f), 0.04f, 0.35f);
                                            }
                                        }
                                    }
                                }
                                let _e7130 = gloss;
                                let _e7134 = geom_spec_var;
                                std_env_lod = clamp((((1f - _e7130) * 6f) + (f32(_e7134) * 10f)), 0f, 6f);
                                let _e7143 = env_gain;
                                if (_e7143 > 0.01f) {
                                    let _e7146 = r;
                                    let _e7147 = std_env_lod;
                                    let _e7148 = env(_e7146, _e7147);
                                    let _e7149 = frame;
                                    let _e7153 = occ_refl;
                                    let _e7155 = env_gain;
                                    local_191 = (((_e7148 * _e7149.reflect_tint.xyz) * _e7153) * _e7155);
                                } else {
                                    local_191 = vec3(0f);
                                }
                                let _e7160 = local_191;
                                reflection_1 = _e7160;
                                let _e7164 = gloss;
                                spec_exp = mix(8f, 400f, _e7164);
                                let _e7167 = gloss;
                                spec_gain = _e7167;
                                let _e7169 = klass;
                                if (_e7169 == kInterior) {
                                    {
                                        let _e7171 = submat;
                                        if (_e7171 == 23u) {
                                            {
                                                spec_gain = 0f;
                                            }
                                        } else {
                                            let _e7175 = submat;
                                            let _e7178 = submat;
                                            if ((_e7175 == 5u) || (_e7178 == 19u)) {
                                                {
                                                    let _e7184 = gloss;
                                                    spec_exp = mix(16f, 120f, _e7184);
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
                                    let _e7188 = is_matte_paint;
                                    let _e7189 = kIsInstPass;
                                    let _e7192 = flags;
                                    if ((_e7188 && !(_e7189)) && ((_e7192 & kFlagInstanced) == 0u)) {
                                        {
                                            let _e7197 = frame;
                                            spec_exp = clamp(_e7197.paint_shader_b.y, 4f, 64f);
                                            let _e7203 = frame;
                                            spec_gain = clamp((_e7203.paint_shader_b.x * 0.14f), 0.08f, 0.48f);
                                        }
                                    }
                                }
                                let _e7211 = spec_exp;
                                let _e7212 = geom_spec_var;
                                let _e7213 = spec_aa_power(_e7211, _e7212);
                                spec_exp_aa = _e7213;
                                let _e7215 = nh_3;
                                let _e7216 = spec_exp_aa;
                                let _e7217 = safe_spec_pow(_e7215, _e7216);
                                spec_pow_v = f32(_e7217);
                                let _e7220 = frame;
                                if (kDriveMode || (_e7220.drive.w > 0.5f)) {
                                    let _e7226 = direct_col;
                                    let _e7227 = spec_pow_v;
                                    let _e7229 = spec_exp_aa;
                                    let _e7238 = ndl;
                                    let _e7240 = lit_2;
                                    let _e7242 = spec_gain;
                                    let _e7244 = dyn_spec_std;
                                    let _e7245 = klass;
                                    if (_e7245 == kInterior) {
                                        let _e7247 = spec_gain;
                                        local_192 = _e7247;
                                    } else {
                                        local_192 = 1f;
                                    }
                                    let _e7250 = local_192;
                                    local_193 = ((((((_e7226 * _e7227) * min((f32((_e7229 + 8f)) * 0.04f), 12f)) * _e7238) * _e7240) * _e7242) + (_e7244 * _e7250));
                                } else {
                                    let _e7253 = spec_pow_v;
                                    let _e7254 = direct_col;
                                    let _e7256 = spec_gain;
                                    let _e7258 = spec_exp_aa;
                                    let _e7261 = spec_exp;
                                    local_193 = (((_e7253 * _e7254) * _e7256) * clamp(f32(((_e7258 + 2f) / (_e7261 + 2f))), 0.3f, 1f));
                                }
                                let _e7271 = local_193;
                                highlight = _e7271;
                                let _e7273 = base;
                                let _e7275 = metal;
                                let _e7278 = diffuse_scale;
                                let _e7280 = diffuse_light;
                                let _e7282 = specular_colour;
                                let _e7283 = reflection_1;
                                let _e7284 = highlight;
                                let _e7288 = emissive;
                                colour_2 = (((((_e7273 * (1f - _e7275)) * _e7278) * _e7280) + (_e7282 * (_e7283 + _e7284))) + _e7288);
                                let _e7290 = kAllowOpaqueMats;
                                let _e7291 = kIsInstPass;
                                let _e7295 = klass;
                                if ((_e7290 && !((kMobileFast && _e7291))) && (_e7295 == kTyre)) {
                                    {
                                        let _e7298 = nh_3;
                                        let _e7299 = nh_3;
                                        nh2_ = (_e7298 * _e7299);
                                        let _e7302 = nh2_;
                                        let _e7303 = nh2_;
                                        let _e7305 = nh_3;
                                        let _e7309 = ndl;
                                        let _e7311 = lit_2;
                                        rubber_spec = (((((_e7302 * _e7303) * _e7305) * 0.16f) * _e7309) * _e7311);
                                        let _e7314 = omv_std2_;
                                        let _e7315 = omv_std;
                                        rubber_rim = ((_e7314 * _e7315) * 0.06f);
                                        if kMobileFast {
                                            let _e7320 = diffuse_light;
                                            local_194 = _e7320;
                                        } else {
                                            let _e7321 = n_6;
                                            let _e7323 = env(_e7321, 5f);
                                            local_194 = _e7323;
                                        }
                                        let _e7325 = local_194;
                                        tyre_env = _e7325;
                                        let _e7327 = colour_2;
                                        let _e7328 = direct_col;
                                        let _e7329 = rubber_spec;
                                        let _e7331 = tyre_env;
                                        let _e7332 = rubber_rim;
                                        let _e7334 = occlusion;
                                        colour_2 = (_e7327 + ((_e7328 * _e7329) + ((_e7331 * _e7332) * _e7334)));
                                    }
                                }
                            }
                        }
                    }
                }
            }
            let _e7338 = frame;
            let _e7346 = flags;
            if ((kDriveMode || (_e7338.drive.w > 0.5f)) && ((kCarPassMode != 0i) || ((_e7346 & kFlagMirror) == 0u))) {
                {
                    let _e7352 = kIsGlassAdd;
                    let _e7353 = klass;
                    let _e7355 = flags;
                    let _e7360 = submat;
                    is_add_pass = (_e7352 || (((_e7353 == kGlass) && ((_e7355 & kFlagCover) != 0u)) && (_e7360 == 8u)));
                    let _e7366 = is_add_pass;
                    let _e7368 = klass;
                    let _e7370 = is_fading_spoke;
                    if (!(_e7366) && ((_e7368 == kGlass) || _e7370)) {
                        let _e7373 = alpha_2;
                        local_195 = _e7373;
                    } else {
                        local_195 = 1f;
                    }
                    let _e7376 = local_195;
                    haze_alpha = _e7376;
                    let _e7378 = colour_2;
                    let _e7379 = eye_dist;
                    let _e7380 = view;
                    let _e7382 = up_3;
                    let _e7383 = key;
                    let _e7384 = haze_alpha;
                    let _e7385 = is_add_pass;
                    let _e7386 = apply_car_haze_dir(_e7378, _e7379, -(_e7380), _e7382, _e7383, _e7384, _e7385);
                    colour_2 = _e7386;
                }
            }
            let _e7387 = colour_2;
            let _e7388 = frame;
            colour_2 = (_e7387 * _e7388.options.x);
            let _e7392 = alpha_2;
            out_a = _e7392;
            let _e7396 = kIsGlassAdd;
            let _e7398 = flags;
            let _e7402 = is_fading_spoke;
            let _e7404 = klass;
            let _e7406 = submat;
            if (!(_e7396) && ((((_e7398 & kFlagBlurRim) != 0u) || _e7402) || ((_e7404 == kGlass) && (_e7406 == 6u)))) {
                {
                    post_premul = true;
                    let _e7413 = alpha_2;
                    out_a = _e7413;
                }
            } else {
                let _e7415 = kAllowOpaqueMats;
                let _e7417 = klass;
                let _e7420 = flags;
                let _e7427 = flags;
                if (((((kLinearOut && kEnableSsr) && _e7415) && (_e7417 != kGlass)) && ((_e7420 & kFlagCutout) == 0u)) && ((kCarPassMode != 0i) || ((_e7427 & kFlagMirror) == 0u))) {
                    {
                        let _e7433 = is_clearcoat;
                        if _e7433 {
                            {
                                let _e7434 = is_factory_matte;
                                if _e7434 {
                                    local_196 = 0f;
                                } else {
                                    let _e7437 = coat_mask;
                                    local_196 = clamp((0.52f * _e7437), 0f, 0.58f);
                                }
                                let _e7443 = local_196;
                                out_a = _e7443;
                            }
                        } else {
                            let _e7444 = klass;
                            let _e7446 = submat;
                            if ((_e7444 == kChrome) && (_e7446 != 24u)) {
                                {
                                    out_a = 0.95f;
                                }
                            } else {
                                let _e7451 = klass;
                                let _e7453 = submat;
                                if ((_e7451 == kOpaque) && (_e7453 == 26u)) {
                                    {
                                        out_a = 0.7f;
                                    }
                                } else {
                                    let _e7458 = klass;
                                    if (_e7458 == kRim) {
                                        {
                                            let _e7460 = submat;
                                            if (_e7460 == 1u) {
                                                local_198 = 0.85f;
                                            } else {
                                                let _e7464 = submat;
                                                let _e7467 = submat;
                                                if ((_e7464 == 2u) || (_e7467 == 14u)) {
                                                    local_197 = 0f;
                                                } else {
                                                    local_197 = 0.45f;
                                                }
                                                let _e7474 = local_197;
                                                local_198 = _e7474;
                                            }
                                            let _e7476 = local_198;
                                            out_a = _e7476;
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
            let _e7478 = colour_2;
            let _e7479 = out_rgb(_e7478);
            encoded_rgb = _e7479;
            let _e7481 = post_premul;
            if _e7481 {
                let _e7482 = encoded_rgb;
                let _e7483 = out_a;
                encoded_rgb = (_e7482 * _e7483);
            }
            let _e7485 = encoded_rgb;
            let _e7486 = out_a;
            out_color = vec4<f32>(_e7485.x, _e7485.y, _e7485.z, _e7486);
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
