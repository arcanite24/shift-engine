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
    var dyn_coat_alpha: f32;
    var local_134: f32;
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
    var local_151: vec3<f32>;
    var met_cube: vec3<f32>;
    var local_152: vec4<f32>;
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
    var local_153: vec3<f32>;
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
    var local_154: f32;
    var rotor_r: f32;
    var pad_ring: f32;
    var is_rear_rotor: bool;
    var front_h: f32;
    var local_155: f32;
    var rear_h: f32;
    var local_156: f32;
    var reflection: vec3<f32>;
    var omv_std: f32;
    var omv_std2_: f32;
    var fresnel: f32;
    var specular_colour: vec3<f32>;
    var env_gain: f32;
    var local_157: f32;
    var local_158: f32;
    var local_159: f32;
    var std_env_lod: f32;
    var local_160: vec3<f32>;
    var reflection_1: vec3<f32>;
    var spec_exp: f32;
    var spec_gain: f32;
    var spec_exp_aa: f32;
    var spec_pow_v: f32;
    var local_161: f32;
    var local_162: vec3<f32>;
    var highlight: vec3<f32>;
    var nh2_: f32;
    var rubber_spec: f32;
    var rubber_rim: f32;
    var local_163: vec3<f32>;
    var tyre_env: vec3<f32>;
    var out_a: f32;
    var post_premul: bool = false;
    var local_164: f32;
    var local_165: f32;
    var local_166: f32;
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
                    let _e821 = t1_;
                    base = _e821.xyz;
                }
            }
            let _e823 = kAllowOpaqueMats;
            let _e824 = klass;
            if (_e823 && (_e824 == kPaint)) {
                {
                    let _e827 = draw_tint;
                    paint_col = _e827.xyz;
                    let _e830 = kIsInstPass;
                    let _e831 = flags;
                    is_inst_paint = (_e830 || ((_e831 & kFlagInstanced) != 0u));
                    let _e837 = is_inst_paint;
                    let _e839 = v_instance_1;
                    let _e843 = global.car_instances[_e839].lamp_rgb[0];
                    if (_e837 && (_e843.w > 0.5f)) {
                        {
                            let _e849 = v_instance_1;
                            let _e853 = global.car_instances[_e849].lamp_rgb[0];
                            paint_col = _e853.xyz;
                        }
                    }
                    let _e855 = is_inst_paint;
                    if _e855 {
                        let _e856 = v_instance_1;
                        let _e858 = global.car_instances[_e856];
                        local_59 = _e858.stripe.w;
                    } else {
                        local_59 = 0f;
                    }
                    let _e863 = local_59;
                    inst_fin_enc = _e863;
                    let _e865 = kIsInstPass;
                    let _e867 = flags;
                    let _e872 = frame;
                    let _e880 = submat;
                    let _e884 = submat;
                    let _e888 = submat;
                    let _e893 = frame.region_finish[(_e888 - 1u)];
                    use_reg = ((((!(_e865) && (((_e867 & kFlagInstanced) == 0u) || (!(kDriveMode) && (_e872.drive.w < 0.5f)))) && (_e880 >= 1u)) && (_e884 <= 3u)) && (_e893.w > 0.5f));
                    let _e899 = use_reg;
                    if _e899 {
                        let _e900 = submat;
                        let _e905 = frame.region_finish[(_e900 - 1u)];
                        local_60 = _e905;
                    } else {
                        let _e906 = frame;
                        local_60 = _e906.paint_finish;
                    }
                    let _e909 = local_60;
                    reg_fin = _e909;
                    let _e911 = use_reg;
                    if _e911 {
                        let _e912 = submat;
                        let _e917 = frame.region_two_tone[(_e912 - 1u)];
                        local_61 = _e917;
                    } else {
                        let _e918 = frame;
                        local_61 = _e918.paint_two_tone;
                    }
                    let _e921 = local_61;
                    reg_tt = _e921;
                    let _e923 = kIsInstPass;
                    if _e923 {
                        let _e924 = inst_fin_enc;
                        if (_e924 > 0.5f) {
                            let _e927 = inst_fin_enc;
                            local_64 = (i32((_e927 + 0.5f)) - 1i);
                        } else {
                            let _e933 = draw;
                            if (_e933.params.w > 0.5f) {
                                let _e938 = draw;
                                local_63 = (i32((_e938.params.w + 0.5f)) - 1i);
                            } else {
                                let _e946 = flags;
                                if ((_e946 & kFlagMetallic) != 0u) {
                                    local_62 = 1i;
                                } else {
                                    local_62 = 0i;
                                }
                                let _e953 = local_62;
                                local_63 = _e953;
                            }
                            let _e955 = local_63;
                            local_64 = _e955;
                        }
                        let _e957 = local_64;
                        local_70 = _e957;
                    } else {
                        let _e958 = use_reg;
                        if _e958 {
                            let _e959 = reg_fin;
                            local_69 = i32((_e959.x + 0.5f));
                        } else {
                            let _e964 = draw;
                            if (_e964.params.w > 0.5f) {
                                let _e969 = draw;
                                local_68 = (i32((_e969.params.w + 0.5f)) - 1i);
                            } else {
                                let _e977 = flags;
                                let _e982 = frame;
                                if (((_e977 & kFlagInstanced) == 0u) || (!(kDriveMode) && (_e982.drive.w < 0.5f))) {
                                    let _e989 = frame;
                                    local_67 = i32((_e989.paint_finish.x + 0.5f));
                                } else {
                                    let _e995 = inst_fin_enc;
                                    if (_e995 > 0.5f) {
                                        let _e998 = inst_fin_enc;
                                        local_66 = (i32((_e998 + 0.5f)) - 1i);
                                    } else {
                                        let _e1004 = flags;
                                        if ((_e1004 & kFlagMetallic) != 0u) {
                                            local_65 = 1i;
                                        } else {
                                            local_65 = 0i;
                                        }
                                        let _e1011 = local_65;
                                        local_66 = _e1011;
                                    }
                                    let _e1013 = local_66;
                                    local_67 = _e1013;
                                }
                                let _e1015 = local_67;
                                local_68 = _e1015;
                            }
                            let _e1017 = local_68;
                            local_69 = _e1017;
                        }
                        let _e1019 = local_69;
                        local_70 = _e1019;
                    }
                    let _e1021 = local_70;
                    finish = _e1021;
                    let _e1023 = draw_tint;
                    xml_paint_scale = clamp(_e1023.w, 0.15f, 1.85f);
                    let _e1029 = finish;
                    if (_e1029 == 1i) {
                        {
                            flake_boost = 1f;
                            is_clearcoat = true;
                            paint_metallic = 1f;
                            paint_scale = 0.5f;
                            gloss = 0.94f;
                            reflectivity = 0.0465f;
                        }
                    } else {
                        let _e1038 = finish;
                        if (_e1038 == 2i) {
                            {
                                is_matte_paint = true;
                                let _e1042 = is_inst_paint;
                                let _e1044 = use_reg;
                                use_matte_ubo = (!(_e1042) && !(_e1044));
                                let _e1048 = use_matte_ubo;
                                if _e1048 {
                                    let _e1049 = frame;
                                    local_71 = clamp(_e1049.paint_shader_a.x, 1.05f, 2.6f);
                                } else {
                                    local_71 = 1.32f;
                                }
                                let _e1057 = local_71;
                                m_fidx = _e1057;
                                let _e1059 = use_matte_ubo;
                                if _e1059 {
                                    let _e1060 = frame;
                                    local_72 = clamp(_e1060.paint_shader_a.y, 0f, 1.2f);
                                } else {
                                    local_72 = 0.3f;
                                }
                                let _e1068 = local_72;
                                m_fscl = _e1068;
                                let _e1070 = use_matte_ubo;
                                if _e1070 {
                                    let _e1071 = frame;
                                    local_73 = clamp(_e1071.paint_shader_a.z, 0.05f, 1.2f);
                                } else {
                                    local_73 = 0.25f;
                                }
                                let _e1079 = local_73;
                                m_cube = _e1079;
                                let _e1081 = m_fidx;
                                let _e1084 = m_fidx;
                                m_f0_ = ((_e1081 - 1f) / (_e1084 + 1f));
                                let _e1089 = use_matte_ubo;
                                if _e1089 {
                                    let _e1090 = frame;
                                    local_74 = clamp(_e1090.paint_shader_b.y, 2f, 64f);
                                } else {
                                    local_74 = 12f;
                                }
                                let _e1098 = local_74;
                                m_p2_ = _e1098;
                                metal = 0.04f;
                                let _e1102 = m_p2_;
                                gloss = clamp((0.14f + (sqrt(_e1102) * 0.032f)), 0.14f, 0.42f);
                                let _e1110 = m_f0_;
                                let _e1111 = m_f0_;
                                let _e1113 = m_fscl;
                                let _e1117 = m_cube;
                                reflectivity = clamp(((((_e1110 * _e1111) * max(_e1113, 0.18f)) * max(_e1117, 0.2f)) * 1.4f), 0.012f, 0.065f);
                            }
                        } else {
                            let _e1126 = kIsInstPass;
                            let _e1128 = finish;
                            if (!(_e1126) && (_e1128 == 3i)) {
                                {
                                    let _e1133 = nv;
                                    let _e1134 = nv;
                                    sin2_t = (max((1f - (_e1133 * _e1134)), 0f) / 2.4025f);
                                    let _e1145 = sin2_t;
                                    cos_t = sqrt(max((1f - _e1145), 0f));
                                    let _e1151 = reg_fin;
                                    tt_scale = max(_e1151.y, 0.15f);
                                    let _e1156 = reg_fin;
                                    tt_bias = _e1156.z;
                                    let _e1159 = reg_tt;
                                    tt_pow = max(_e1159.w, 1f);
                                    let _e1165 = cos_t;
                                    let _e1167 = tt_pow;
                                    let _e1175 = tt_scale;
                                    let _e1180 = tt_bias;
                                    fres = clamp(((pow((1f - _e1165), clamp((_e1167 * 0.25f), 0.8f, 5f)) * (1.35f + (_e1175 * 2.2f))) + _e1180), 0f, 1f);
                                    let _e1186 = paint_col;
                                    let _e1187 = reg_tt;
                                    let _e1189 = fres;
                                    paint_col = mix(_e1186, _e1187.xyz, vec3(_e1189));
                                    flake_boost = 1.15f;
                                    is_clearcoat = true;
                                    paint_metallic = 1f;
                                    paint_scale = 0.5f;
                                    gloss = 0.95f;
                                    reflectivity = 0.0465f;
                                }
                            } else {
                                let _e1198 = finish;
                                if (_e1198 == 4i) {
                                    {
                                        metal = 0.94f;
                                        gloss = 0.97f;
                                        reflectivity = 0.72f;
                                    }
                                } else {
                                    let _e1204 = kIsInstPass;
                                    let _e1206 = finish;
                                    if (!(_e1204) && (_e1206 == 5i)) {
                                        {
                                            let _e1210 = n_6;
                                            an_c = abs(_e1210);
                                            let _e1213 = an_c;
                                            let _e1215 = an_c;
                                            let _e1218 = an_c;
                                            let _e1220 = an_c;
                                            if ((_e1213.y >= _e1215.x) && (_e1218.y >= _e1220.z)) {
                                                let _e1224 = v_local_pos_1;
                                                local_76 = _e1224.xz;
                                            } else {
                                                let _e1226 = an_c;
                                                let _e1228 = an_c;
                                                if (_e1226.x >= _e1228.z) {
                                                    let _e1231 = v_local_pos_1;
                                                    local_75 = _e1231.zy;
                                                } else {
                                                    let _e1233 = v_local_pos_1;
                                                    local_75 = _e1233.xy;
                                                }
                                                let _e1236 = local_75;
                                                local_76 = _e1236;
                                            }
                                            let _e1238 = local_76;
                                            cuv = _e1238;
                                            let _e1240 = flags;
                                            if ((_e1240 & kFlagCarbonTex) != 0u) {
                                                {
                                                    let _e1244 = cuv;
                                                    cf_uv = (_e1244 * 12f);
                                                    let _e1248 = cf_uv;
                                                    let _e1249 = textureSample(slot1_tex, slot1_smp, _e1248);
                                                    cf_tex = _e1249;
                                                    let _e1251 = cf_uv;
                                                    let _e1252 = textureSample(normal_map_tex, normal_map_smp, _e1251);
                                                    cf_nm = (((_e1252.xy * 2f) - vec2(1f)) * 0.85f);
                                                    let _e1263 = cf_nm;
                                                    let _e1264 = cf_nm;
                                                    cf_nz = sqrt(max((1f - dot(_e1263, _e1264)), 0.04f));
                                                    let _e1271 = T_frame;
                                                    let _e1272 = cf_nm;
                                                    let _e1275 = B_frame;
                                                    let _e1276 = cf_nm;
                                                    let _e1280 = n_6;
                                                    let _e1281 = cf_nz;
                                                    n_6 = normalize((((_e1271 * _e1272.x) + (_e1275 * _e1276.y)) + (_e1280 * _e1281)));
                                                    let _e1285 = view;
                                                    let _e1287 = n_6;
                                                    r = reflect(-(_e1285), _e1287);
                                                    let _e1289 = n_6;
                                                    let _e1290 = view;
                                                    nv = clamp(dot(_e1289, _e1290), 0f, 1f);
                                                    let _e1295 = paint_col;
                                                    let _e1298 = paint_col;
                                                    let _e1301 = cf_tex;
                                                    paint_col = mix((_e1295 * 0.22f), (_e1298 * 0.62f), vec3(_e1301.w));
                                                }
                                            } else {
                                                {
                                                    let _e1305 = v_local_pos_1;
                                                    let _e1309 = v_local_pos_1;
                                                    wuv = ((_e1305.xz * 55f) + (_e1309.yy * 55f));
                                                    let _e1315 = wuv;
                                                    let _e1318 = wuv;
                                                    weave = (sin(_e1315.x) * cos(_e1318.y));
                                                    let _e1323 = paint_col;
                                                    let _e1326 = paint_col;
                                                    let _e1331 = weave;
                                                    paint_col = mix((_e1323 * 0.22f), (_e1326 * 0.52f), vec3((0.5f + (0.5f * _e1331))));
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
                                        let _e1342 = kAllowFullSpecial;
                                        let _e1343 = finish;
                                        if (_e1342 && (_e1343 == 6i)) {
                                            {
                                                let _e1347 = v_local_pos_1;
                                                let _e1351 = v_local_pos_1;
                                                let _e1355 = fbm((_e1351.xz * 6f));
                                                ring = sin((((_e1347.z * 16f) + (_e1355 * 4f)) * 3.14159f));
                                                let _e1363 = paint_col;
                                                let _e1366 = paint_col;
                                                let _e1371 = ring;
                                                paint_col = mix((_e1363 * 0.45f), (_e1366 * 1.05f), vec3((0.5f + (0.5f * _e1371))));
                                                is_clearcoat = true;
                                                paint_metallic = 0f;
                                                paint_scale = 1f;
                                                gloss = 0.78f;
                                                reflectivity = 0.047f;
                                            }
                                        } else {
                                            let _e1381 = kAllowFullSpecial;
                                            let _e1382 = finish;
                                            if (_e1381 && (_e1382 == 7i)) {
                                                {
                                                    let _e1386 = v_local_pos_1;
                                                    let _e1390 = v_local_pos_1;
                                                    let _e1396 = fbm(((_e1386.xz * 3.2f) + vec2((_e1390.y * 2.4f))));
                                                    c1_ = _e1396;
                                                    let _e1398 = v_local_pos_1;
                                                    let _e1402 = v_local_pos_1;
                                                    let _e1411 = fbm((((_e1398.xz * 5.8f) - vec2((_e1402.y * 3.1f))) + vec2(7.3f)));
                                                    c2_ = _e1411;
                                                    let _e1413 = paint_col;
                                                    dark_c = (_e1413 * 0.3f);
                                                    let _e1417 = paint_col;
                                                    let _e1418 = reg_tt;
                                                    mid_c = mix(_e1417, _e1418.xyz, vec3(0.6f));
                                                    let _e1424 = c1_;
                                                    if (_e1424 < 0.42f) {
                                                        let _e1427 = dark_c;
                                                        local_78 = _e1427;
                                                    } else {
                                                        let _e1428 = c2_;
                                                        if (_e1428 > 0.56f) {
                                                            let _e1431 = mid_c;
                                                            local_77 = _e1431;
                                                        } else {
                                                            let _e1432 = paint_col;
                                                            local_77 = _e1432;
                                                        }
                                                        let _e1434 = local_77;
                                                        local_78 = _e1434;
                                                    }
                                                    let _e1436 = local_78;
                                                    paint_col = _e1436;
                                                    metal = 0f;
                                                    gloss = 0.18f;
                                                    reflectivity = 0.02f;
                                                }
                                            } else {
                                                {
                                                    is_clearcoat = true;
                                                    reflectivity = 0.047f;
                                                    gloss = 0.95f;
                                                    let _e1443 = flags;
                                                    if ((_e1443 & kFlagMetallic) != 0u) {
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
                    let _e1450 = use_reg;
                    let _e1452 = finish;
                    let _e1455 = finish;
                    let _e1459 = finish;
                    if (!(_e1450) && (((_e1452 == 0i) || (_e1455 == 1i)) || (_e1459 == 2i))) {
                        {
                            let _e1464 = kIsInstPass;
                            let _e1466 = flags;
                            if (!(_e1464) && ((_e1466 & kFlagInstanced) == 0u)) {
                                {
                                    let _e1471 = frame;
                                    m_scale = _e1471.paint_shader_d.y;
                                    let _e1475 = m_scale;
                                    if (_e1475 > 0.001f) {
                                        {
                                            let _e1478 = frame;
                                            m_pow = clamp(_e1478.paint_shader_c.w, 0.25f, 16f);
                                            let _e1485 = frame;
                                            m_bias = _e1485.paint_shader_d.x;
                                            let _e1490 = nv;
                                            let _e1492 = m_pow;
                                            let _e1494 = m_scale;
                                            let _e1496 = m_bias;
                                            m_t = clamp(((pow((1f - _e1490), _e1492) * _e1494) + _e1496), 0f, 1f);
                                            let _e1502 = paint_col;
                                            let _e1503 = frame;
                                            let _e1506 = m_t;
                                            let _e1508 = t0_;
                                            paint_col = mix(_e1502, _e1503.paint_shader_c.xyz, vec3((_e1506 * (1f - _e1508.w))));
                                        }
                                    }
                                }
                            } else {
                                let _e1514 = finish;
                                if (_e1514 == 1i) {
                                    {
                                        let _e1517 = paint_col;
                                        inst_flop = (_e1517 * vec3<f32>(0.58f, 0.6f, 0.68f));
                                        let _e1525 = nv;
                                        m_t_1 = clamp((pow((1f - _e1525), 3.2f) * 0.28f), 0f, 0.45f);
                                        let _e1535 = paint_col;
                                        let _e1536 = inst_flop;
                                        let _e1537 = m_t_1;
                                        let _e1539 = t0_;
                                        paint_col = mix(_e1535, _e1536, vec3((_e1537 * (1f - _e1539.w))));
                                    }
                                }
                            }
                        }
                    }
                    let _e1545 = flags;
                    if ((_e1545 & kFlagStripe) != 0u) {
                        let _e1549 = t0_;
                        let _e1551 = stripe_rgb;
                        local_79 = (_e1549.xyz * _e1551);
                    } else {
                        let _e1553 = t0_;
                        local_79 = _e1553.xyz;
                    }
                    let _e1556 = local_79;
                    texel = _e1556;
                    let _e1558 = paint_col;
                    let _e1559 = texel;
                    let _e1560 = t0_;
                    base = mix(_e1558, _e1559, vec3(_e1560.w));
                    let _e1564 = use_reg;
                    let _e1566 = draw;
                    let _e1572 = finish;
                    let _e1575 = finish;
                    let _e1579 = finish;
                    let _e1584 = xml_paint_scale;
                    if (((!(_e1564) && (_e1566.params.w <= 0.5f)) && (((_e1572 == 0i) || (_e1575 == 1i)) || (_e1579 == 2i))) && (abs((_e1584 - 1f)) > 0.01f)) {
                        {
                            let _e1591 = xml_paint_scale;
                            paint_scale = _e1591;
                        }
                    }
                    let _e1592 = paint_metallic;
                    let _e1594 = t0_;
                    paint_metallic = (_e1592 * (1f - _e1594.w));
                    let _e1598 = paint_scale;
                    let _e1600 = t0_;
                    paint_scale = mix(_e1598, 1f, _e1600.w);
                    let _e1603 = flags;
                    if ((_e1603 & kFlagRaceLivery) != 0u) {
                        {
                            let _e1607 = t0_;
                            base = _e1607.xyz;
                            paint_metallic = 0f;
                            paint_scale = 1f;
                        }
                    }
                    let _e1611 = kIsInstPass;
                    if !(_e1611) {
                        {
                            let _e1613 = flags;
                            let _e1617 = frame;
                            if (((_e1613 & kFlagLivery) != 0u) && (_e1617.options.z > 1.5f)) {
                                {
                                    let _e1623 = v_uv0_1;
                                    let _e1624 = textureSample(livery_tex, livery_smp, _e1623);
                                    liv = _e1624;
                                    let _e1626 = liv;
                                    let _e1629 = t0_;
                                    mask_a = (_e1626.w * (1f - _e1629.w));
                                    let _e1634 = base;
                                    let _e1635 = liv;
                                    let _e1637 = mask_a;
                                    base = mix(_e1634, _e1635.xyz, vec3(_e1637));
                                    let _e1640 = paint_metallic;
                                    let _e1642 = mask_a;
                                    paint_metallic = (_e1640 * (1f - (_e1642 * 0.85f)));
                                    let _e1647 = paint_scale;
                                    let _e1649 = mask_a;
                                    paint_scale = mix(_e1647, 1f, _e1649);
                                    let _e1651 = metal;
                                    let _e1653 = mask_a;
                                    metal = mix(_e1651, 0.04f, (_e1653 * 0.85f));
                                    let _e1657 = gloss;
                                    let _e1659 = mask_a;
                                    gloss = mix(_e1657, 0.9f, (_e1659 * 0.75f));
                                }
                            } else {
                                let _e1663 = flags;
                                let _e1667 = frame;
                                if (((_e1663 & kFlagLivery) != 0u) && (_e1667.options.z > 0.5f)) {
                                    {
                                        let _e1673 = base;
                                        let _e1679 = v_uv0_1;
                                        let _e1680 = textureSample(livery_tex, livery_smp, _e1679);
                                        let _e1684 = t0_;
                                        base = mix(_e1673, vec3<f32>(1f, 0f, 1f), vec3(((0.5f * _e1680.x) * (1f - _e1684.w))));
                                    }
                                }
                            }
                        }
                    }
                }
            } else {
                let _e1690 = kAllowOpaqueMats;
                let _e1691 = klass;
                if (_e1690 && (_e1691 == kCaliper)) {
                    {
                        let _e1694 = draw_tint;
                        let _e1696 = t0_;
                        let _e1698 = t0_;
                        base = mix(_e1694.xyz, _e1696.xyz, vec3(_e1698.w));
                        gloss = 0.65f;
                    }
                } else {
                    let _e1703 = kAllowOpaqueMats;
                    let _e1704 = klass;
                    if (_e1703 && (_e1704 == kLamp)) {
                        {
                            let _e1707 = flags;
                            if ((_e1707 & kFlagSlot1_) != 0u) {
                                let _e1711 = t1_;
                                local_80 = _e1711.xyz;
                            } else {
                                let _e1713 = t0_;
                                local_80 = _e1713.xyz;
                            }
                            let _e1716 = local_80;
                            base = _e1716;
                            let _e1717 = flags;
                            lamp_emissive = ((_e1717 & kFlagLampEmissive) != 0u);
                            let _e1722 = lamp_emissive;
                            if _e1722 {
                                local_81 = 0.3f;
                            } else {
                                local_81 = 0.14f;
                            }
                            let _e1726 = local_81;
                            reflectivity = _e1726;
                            let _e1727 = lamp_emissive;
                            if _e1727 {
                                local_82 = 0.85f;
                            } else {
                                local_82 = 0.62f;
                            }
                            let _e1731 = local_82;
                            gloss = _e1731;
                            let _e1732 = lamp_emissive;
                            if _e1732 {
                                local_83 = 0.5f;
                            } else {
                                local_83 = 0.35f;
                            }
                            let _e1736 = local_83;
                            metal = _e1736;
                            let _e1737 = lamp_emissive;
                            if !(_e1737) {
                                {
                                    let _e1739 = base;
                                    base = (_e1739 * 0.28f);
                                }
                            }
                            let _e1744 = kIsInstPass;
                            let _e1746 = flags;
                            if (!(_e1744) && ((_e1746 & kFlagInstanced) == 0u)) {
                                {
                                    let _e1751 = v_local_pos_1;
                                    is_front = (_e1751.z < 0f);
                                    let _e1756 = v_local_pos_1;
                                    is_left = (_e1756.x < 0f);
                                    let _e1761 = is_front;
                                    if _e1761 {
                                        let _e1762 = is_left;
                                        if _e1762 {
                                            let _e1763 = frame;
                                            local_84 = _e1763.damage_corners.x;
                                        } else {
                                            let _e1766 = frame;
                                            local_84 = _e1766.damage_corners.y;
                                        }
                                        let _e1770 = local_84;
                                        local_86 = _e1770;
                                    } else {
                                        let _e1771 = is_left;
                                        if _e1771 {
                                            let _e1772 = frame;
                                            local_85 = _e1772.damage_corners.z;
                                        } else {
                                            let _e1775 = frame;
                                            local_85 = _e1775.damage_corners.w;
                                        }
                                        let _e1779 = local_85;
                                        local_86 = _e1779;
                                    }
                                    let _e1781 = local_86;
                                    corner_dmg = _e1781;
                                    let _e1783 = corner_dmg;
                                    let _e1786 = frame;
                                    if ((_e1783 <= 0.001f) && (_e1786.damage_dirt.w > 0.01f)) {
                                        {
                                            let _e1794 = v_local_pos_1;
                                            let _e1798 = frame;
                                            lf = (smoothstep(0.55f, 1.75f, -(_e1794.z)) * _e1798.damage_zones.x);
                                            let _e1805 = v_local_pos_1;
                                            let _e1808 = frame;
                                            lr = (smoothstep(0.55f, 1.75f, _e1805.z) * _e1808.damage_zones.y);
                                            let _e1815 = v_local_pos_1;
                                            let _e1819 = frame;
                                            ll = (smoothstep(0.35f, 0.88f, -(_e1815.x)) * _e1819.damage_zones.z);
                                            let _e1826 = v_local_pos_1;
                                            let _e1829 = frame;
                                            lri = (smoothstep(0.35f, 0.88f, _e1826.x) * _e1829.damage_zones.w);
                                            let _e1834 = lf;
                                            let _e1835 = lr;
                                            let _e1839 = ll;
                                            let _e1840 = lri;
                                            let _e1848 = frame;
                                            corner_dmg = (clamp(((max(_e1834, _e1835) * 0.72f) + (max(_e1839, _e1840) * 0.35f)), 0f, 1f) * _e1848.damage_dirt.w);
                                        }
                                    }
                                    let _e1852 = corner_dmg;
                                    if (_e1852 >= 0.45f) {
                                        {
                                            let _e1857 = corner_dmg;
                                            shatter = smoothstep(0.45f, 0.78f, _e1857);
                                            lamp_alive = 0f;
                                            let _e1861 = base;
                                            let _e1864 = shatter;
                                            base = (_e1861 * mix(0.55f, 0.25f, _e1864));
                                            let _e1867 = gloss;
                                            let _e1870 = shatter;
                                            gloss = (_e1867 * mix(0.45f, 0.18f, _e1870));
                                        }
                                    } else {
                                        let _e1873 = corner_dmg;
                                        if (_e1873 > 0.22f) {
                                            {
                                                let _e1880 = corner_dmg;
                                                lamp_alive = mix(1f, 0.65f, smoothstep(0.22f, 0.45f, _e1880));
                                            }
                                        }
                                    }
                                }
                            }
                            let _e1883 = flags;
                            if ((_e1883 & kFlagLampEmissive) != 0u) {
                                {
                                    let _e1887 = base;
                                    let _e1889 = base;
                                    let _e1891 = base;
                                    peak = max(_e1887.x, max(_e1889.y, _e1891.z));
                                    let _e1900 = peak;
                                    lens_detail = mix(0.65f, 1.3f, smoothstep(0.02f, 0.6f, _e1900));
                                    let _e1906 = nv;
                                    ang = (0.65f + (0.35f * pow(_e1906, 0.85f)));
                                    let _e1914 = frame;
                                    lamp_hdr_gain = mix(1.85f, 3.15f, clamp(_e1914.sky_color.w, 0f, 1f));
                                    let _e1922 = draw_tint;
                                    let _e1924 = lens_detail;
                                    let _e1926 = ang;
                                    if kLinearOut {
                                        let _e1928 = lamp_hdr_gain;
                                        local_87 = _e1928;
                                    } else {
                                        local_87 = 0.95f;
                                    }
                                    let _e1931 = local_87;
                                    let _e1933 = lamp_alive;
                                    emissive = ((((_e1922.xyz * _e1924) * _e1926) * _e1931) * _e1933);
                                }
                            }
                        }
                    } else {
                        let _e1935 = kAllowOpaqueMats;
                        let _e1936 = klass;
                        let _e1938 = kAllowFullSpecial;
                        let _e1939 = klass;
                        if (_e1935 && ((_e1936 == kInterior) || (_e1938 && (_e1939 == kGauge)))) {
                            {
                                let _e1944 = flags;
                                if ((_e1944 & kFlagSlot1_) != 0u) {
                                    let _e1948 = t1_;
                                    local_88 = _e1948.xyz;
                                } else {
                                    let _e1950 = t0_;
                                    local_88 = _e1950.xyz;
                                }
                                let _e1953 = local_88;
                                base = _e1953;
                                let _e1954 = frame;
                                head_amt = clamp(_e1954.cockpit_mfd_ext.w, 0f, 1f);
                                let _e1961 = frame;
                                gauge_scale = clamp((_e1961.paint_shader_d.w / 3f), 0f, 3f);
                                let _e1972 = frame;
                                let _e1975 = frame;
                                gauge_night_atten = mix(1f, 0.12f, clamp(max(_e1972.sky_color.w, _e1975.ground_color.w), 0f, 1f));
                                let _e1984 = kAllowFullSpecial;
                                let _e1985 = submat;
                                if (_e1984 && (_e1985 == 15u)) {
                                    {
                                        let _e1993 = base;
                                        base = mix(vec3<f32>(0.78f, 0.12f, 0.025f), _e1993, vec3(0.25f));
                                        let _e1997 = flags;
                                        if ((_e1997 & kFlagLampEmissive) != 0u) {
                                            let _e2001 = draw_tint;
                                            let _e2003 = draw_tint;
                                            let _e2005 = draw_tint;
                                            local_89 = (max(_e2001.x, max(_e2003.y, _e2005.z)) * 0.35f);
                                        } else {
                                            let _e2011 = head_amt;
                                            let _e2012 = gauge_scale;
                                            local_89 = (_e2011 * _e2012);
                                        }
                                        let _e2015 = local_89;
                                        needle_emit = _e2015;
                                        let _e2021 = needle_emit;
                                        if kLinearOut {
                                            local_90 = 0.85f;
                                        } else {
                                            local_90 = 0.65f;
                                        }
                                        let _e2026 = local_90;
                                        let _e2028 = gauge_night_atten;
                                        emissive = (((vec3<f32>(0.95f, 0.18f, 0.04f) * _e2021) * _e2026) * _e2028);
                                        gloss = 0.35f;
                                    }
                                } else {
                                    let _e2031 = kAllowFullSpecial;
                                    let _e2032 = submat;
                                    if (_e2031 && (_e2032 == 16u)) {
                                        {
                                            let _e2036 = draw;
                                            let _e2041 = draw;
                                            if ((_e2036.uv1_.y > 0.01f) && (_e2041.uv1_.w > 0.01f)) {
                                                let _e2047 = v_local_pos_1;
                                                let _e2049 = draw;
                                                let _e2053 = draw;
                                                local_91 = clamp(((_e2047.xy - _e2049.uv1_.xz) * _e2053.uv1_.yw), vec2(0f), vec2(1f));
                                            } else {
                                                let _e2062 = v_uv0_1;
                                                local_91 = clamp(_e2062, vec2(0f), vec2(1f));
                                            }
                                            let _e2069 = local_91;
                                            muv_2 = _e2069;
                                            let _e2071 = muv_2;
                                            let _e2072 = eval_cockpit_mfd(_e2071);
                                            mfd_lit = _e2072;
                                            let _e2078 = mfd_lit;
                                            base = (vec3<f32>(0.015f, 0.022f, 0.032f) + (_e2078 * 0.15f));
                                            if kLinearOut {
                                                local_92 = 0.72f;
                                            } else {
                                                local_92 = 0.65f;
                                            }
                                            let _e2085 = local_92;
                                            let _e2086 = gauge_night_atten;
                                            mfd_gain = (_e2085 * _e2086);
                                            let _e2089 = mfd_lit;
                                            let _e2090 = mfd_gain;
                                            emissive = (_e2089 * _e2090);
                                            gloss = 0.88f;
                                            reflectivity = 0.06f;
                                        }
                                    } else {
                                        let _e2094 = kAllowFullSpecial;
                                        let _e2095 = submat;
                                        if (_e2094 && (_e2095 == 17u)) {
                                            {
                                                let _e2099 = flags;
                                                if ((_e2099 & kFlagNoSlot0_) == 0u) {
                                                    let _e2103 = t0_;
                                                    local_93 = (_e2103.xyz * 0.35f);
                                                } else {
                                                    local_93 = vec3<f32>(0.015f, 0.016f, 0.018f);
                                                }
                                                let _e2112 = local_93;
                                                dial_bg = _e2112;
                                                let _e2114 = flags;
                                                if ((_e2114 & kFlagSlot1_) != 0u) {
                                                    let _e2118 = t1_;
                                                    local_94 = _e2118.xyz;
                                                } else {
                                                    local_94 = vec3(0f);
                                                }
                                                let _e2123 = local_94;
                                                mark = _e2123;
                                                let _e2125 = dial_bg;
                                                let _e2126 = mark;
                                                base = max(_e2125, (_e2126 * 0.58f));
                                                let _e2130 = flags;
                                                if ((_e2130 & kFlagLampEmissive) != 0u) {
                                                    let _e2134 = draw_tint;
                                                    let _e2136 = draw_tint;
                                                    let _e2138 = draw_tint;
                                                    local_95 = (max(_e2134.x, max(_e2136.y, _e2138.z)) * 0.38f);
                                                } else {
                                                    let _e2144 = head_amt;
                                                    let _e2145 = gauge_scale;
                                                    local_95 = (_e2144 * _e2145);
                                                }
                                                let _e2148 = local_95;
                                                dial_emit = _e2148;
                                                let _e2150 = mark;
                                                let _e2151 = dial_emit;
                                                if kLinearOut {
                                                    local_96 = 1.15f;
                                                } else {
                                                    local_96 = 0.9f;
                                                }
                                                let _e2156 = local_96;
                                                let _e2158 = gauge_night_atten;
                                                emissive = (((_e2150 * _e2151) * _e2156) * _e2158);
                                                gloss = 0.32f;
                                            }
                                        } else {
                                            let _e2161 = kAllowFullSpecial;
                                            let _e2163 = klass;
                                            if (!(_e2161) || (_e2163 == kInterior)) {
                                                {
                                                    let _e2166 = flags;
                                                    if ((_e2166 & kFlagSlot1_) != 0u) {
                                                        {
                                                            let _e2170 = t1_;
                                                            let _e2172 = draw_tint;
                                                            base = (_e2170.xyz * _e2172.xyz);
                                                        }
                                                    } else {
                                                        {
                                                            let _e2175 = submat;
                                                            if (_e2175 == 5u) {
                                                                local_97 = vec3<f32>(0.24f, 0.25f, 0.27f);
                                                            } else {
                                                                local_97 = vec3<f32>(0.045f, 0.048f, 0.052f);
                                                            }
                                                            let _e2187 = local_97;
                                                            fallback_col = _e2187;
                                                            let _e2189 = fallback_col;
                                                            let _e2190 = draw_tint;
                                                            base = (_e2189 * _e2190.xyz);
                                                        }
                                                    }
                                                    let _e2193 = submat;
                                                    if (_e2193 == 5u) {
                                                        {
                                                            metal = 0.35f;
                                                            gloss = 0.4f;
                                                            reflectivity = 0.08f;
                                                        }
                                                    } else {
                                                        let _e2199 = submat;
                                                        if (_e2199 == 19u) {
                                                            {
                                                                gloss = 0.62f;
                                                                reflectivity = 0.05f;
                                                            }
                                                        } else {
                                                            let _e2204 = submat;
                                                            if (_e2204 == 23u) {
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
                                                    let _e2211 = flags;
                                                    if ((_e2211 & kFlagSlot1_) != 0u) {
                                                        {
                                                            let _e2217 = t1_;
                                                            surround_a = smoothstep(0.15f, 0.55f, _e2217.w);
                                                            let _e2223 = t1_;
                                                            let _e2225 = t1_;
                                                            let _e2233 = t1_;
                                                            let _e2239 = t1_;
                                                            mint_excess = ((smoothstep(0.04f, 0.16f, (_e2223.y - (_e2225.x * 1.08f))) * smoothstep(0.12f, 0.26f, _e2233.y)) * smoothstep(0.08f, 0.22f, _e2239.z));
                                                            let _e2244 = surround_a;
                                                            let _e2246 = mint_excess;
                                                            keep_dial = (_e2244 * (1f - (_e2246 * 0.94f)));
                                                            let _e2256 = base;
                                                            let _e2257 = keep_dial;
                                                            base = mix(vec3<f32>(0.01f, 0.012f, 0.014f), _e2256, vec3(_e2257));
                                                            let _e2260 = flags;
                                                            if ((_e2260 & kFlagLampEmissive) != 0u) {
                                                                {
                                                                    let _e2264 = base;
                                                                    let _e2265 = draw_tint;
                                                                    let _e2268 = keep_dial;
                                                                    let _e2270 = gauge_night_atten;
                                                                    emissive = (((_e2264 * _e2265.xyz) * _e2268) * _e2270);
                                                                }
                                                            }
                                                        }
                                                    } else {
                                                        let _e2272 = flags;
                                                        if ((_e2272 & kFlagLampEmissive) != 0u) {
                                                            {
                                                                let _e2276 = base;
                                                                let _e2277 = draw_tint;
                                                                let _e2280 = gauge_night_atten;
                                                                emissive = ((_e2276 * _e2277.xyz) * _e2280);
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
                            let _e2283 = kAllowOpaqueMats;
                            let _e2284 = klass;
                            if (_e2283 && (_e2284 == kTyre)) {
                                {
                                    let _e2287 = flags;
                                    if ((_e2287 & kFlagSlot1_) != 0u) {
                                        let _e2291 = t1_;
                                        local_98 = _e2291.xyz;
                                    } else {
                                        local_98 = vec3(0.035f);
                                    }
                                    let _e2296 = local_98;
                                    base = _e2296;
                                    let _e2299 = kIsInstPass;
                                    let _e2301 = flags;
                                    if (!(_e2299) && ((_e2301 & kFlagInstanced) == 0u)) {
                                        {
                                            let _e2306 = frame;
                                            tyre_dirt_amt = _e2306.damage_dirt.y;
                                        }
                                    } else {
                                        let _e2309 = kIsInstPass;
                                        let _e2310 = flags;
                                        if (_e2309 || ((_e2310 & kFlagInstanced) != 0u)) {
                                            {
                                                let _e2315 = v_instance_1;
                                                let _e2317 = global.car_instances[_e2315];
                                                td_bits = u32(round(max(_e2317.pad.w, 0f)));
                                                let _e2325 = td_bits;
                                                tyre_dirt_amt = (f32(((_e2325 >> 8u) & 255u)) * 0.003921569f);
                                            }
                                        }
                                    }
                                    let _e2335 = tyre_dirt_amt;
                                    if (_e2335 > 0.01f) {
                                        {
                                            let _e2338 = kIsPlayerDrive;
                                            let _e2339 = kIsInstPass;
                                            if (_e2338 || _e2339) {
                                                let _e2343 = v_local_pos_1;
                                                let _e2347 = v_local_pos_1;
                                                let _e2354 = v_local_pos_1;
                                                local_99 = (0.5f + ((0.5f * sin(((_e2343.y * 34f) + (_e2347.z * 29f)))) * cos((_e2354.x * 23f))));
                                            } else {
                                                let _e2361 = v_local_pos_1;
                                                let _e2365 = v_local_pos_1;
                                                let _e2369 = v_local_pos_1;
                                                let _e2376 = fbm(((_e2361.yz * 18f) + vec2<f32>((_e2365.x * 14f), (-(_e2369.x) * 11f))));
                                                local_99 = _e2376;
                                            }
                                            let _e2378 = local_99;
                                            mud_n = _e2378;
                                            let _e2380 = tyre_dirt_amt;
                                            let _e2383 = mud_n;
                                            mud = clamp((_e2380 * (0.55f + (0.65f * _e2383))), 0f, 0.88f);
                                            let _e2391 = base;
                                            let _e2396 = mud;
                                            base = mix(_e2391, vec3<f32>(0.16f, 0.11f, 0.065f), vec3(_e2396));
                                        }
                                    }
                                    reflectivity = 0.035f;
                                    gloss = 0.18f;
                                }
                            } else {
                                let _e2401 = kAllowOpaqueMats;
                                let _e2402 = kIsGlassBlend;
                                let _e2404 = klass;
                                if ((_e2401 || _e2402) && (_e2404 == kRim)) {
                                    {
                                        let _e2407 = submat;
                                        if (_e2407 == 1u) {
                                            local_104 = vec3<f32>(0.76f, 0.78f, 0.82f);
                                        } else {
                                            let _e2414 = submat;
                                            if (_e2414 == 2u) {
                                                local_103 = vec3<f32>(0.055f, 0.06f, 0.065f);
                                            } else {
                                                let _e2421 = submat;
                                                let _e2424 = submat;
                                                if ((_e2421 == 3u) || (_e2424 == 13u)) {
                                                    local_102 = vec3<f32>(0.36f, 0.37f, 0.39f);
                                                } else {
                                                    let _e2432 = submat;
                                                    if (_e2432 == 14u) {
                                                        local_101 = vec3<f32>(0.14f, 0.145f, 0.155f);
                                                    } else {
                                                        let _e2439 = submat;
                                                        if (_e2439 == 4u) {
                                                            local_100 = vec3<f32>(0.46f, 0.48f, 0.52f);
                                                        } else {
                                                            local_100 = vec3<f32>(0.56f, 0.58f, 0.62f);
                                                        }
                                                        let _e2451 = local_100;
                                                        local_101 = _e2451;
                                                    }
                                                    let _e2453 = local_101;
                                                    local_102 = _e2453;
                                                }
                                                let _e2455 = local_102;
                                                local_103 = _e2455;
                                            }
                                            let _e2457 = local_103;
                                            local_104 = _e2457;
                                        }
                                        let _e2459 = local_104;
                                        rim_default = _e2459;
                                        let _e2461 = kIsInstPass;
                                        let _e2463 = frame;
                                        let _e2469 = flags;
                                        if ((!(_e2461) && (_e2463.rim_shader.w > 0.5f)) && ((_e2469 & kFlagInstanced) == 0u)) {
                                            let _e2474 = frame;
                                            local_105 = _e2474.rim_tint_dirt.xyz;
                                        } else {
                                            local_105 = vec3(1f);
                                        }
                                        let _e2480 = local_105;
                                        rim_xml_tint = _e2480;
                                        let _e2482 = submat;
                                        let _e2485 = submat;
                                        let _e2489 = submat;
                                        let _e2493 = submat;
                                        is_brake_or_hub = ((((_e2482 == 3u) || (_e2485 == 4u)) || (_e2489 == 13u)) || (_e2493 == 14u));
                                        let _e2498 = is_brake_or_hub;
                                        let _e2500 = submat;
                                        let _e2504 = flags;
                                        is_rim_painted = ((!(_e2498) && (_e2500 != 2u)) && ((_e2504 & kFlagRimPaint) != 0u));
                                        let _e2510 = is_rim_painted;
                                        if _e2510 {
                                            let _e2511 = draw_tint;
                                            let _e2513 = rim_xml_tint;
                                            local_106 = (_e2511.xyz * _e2513);
                                        } else {
                                            let _e2515 = rim_default;
                                            local_106 = _e2515;
                                        }
                                        let _e2517 = local_106;
                                        rim_paint = _e2517;
                                        let _e2519 = draw;
                                        wblur = clamp(_e2519.params.w, 0f, 1f);
                                        let _e2526 = kAllowOpaqueMats;
                                        let _e2527 = kIsGlassBlend;
                                        if (_e2526 || _e2527) {
                                            {
                                                let _e2529 = flags;
                                                if ((_e2529 & kFlagNoSlot0_) == 0u) {
                                                    {
                                                        let _e2533 = is_brake_or_hub;
                                                        if _e2533 {
                                                            {
                                                                let _e2534 = rim_default;
                                                                let _e2535 = t0_;
                                                                let _e2537 = t0_;
                                                                base = mix(_e2534, _e2535.xyz, vec3(_e2537.w));
                                                            }
                                                        } else {
                                                            let _e2541 = is_rim_painted;
                                                            if _e2541 {
                                                                {
                                                                    let _e2542 = t0_;
                                                                    luma_ao = clamp(((dot(_e2542.xyz, vec3<f32>(0.2126f, 0.7152f, 0.0722f)) * 1.45f) + 0.12f), 0.2f, 1.15f);
                                                                    let _e2557 = rim_paint;
                                                                    let _e2558 = luma_ao;
                                                                    let _e2560 = t0_;
                                                                    let _e2562 = t0_;
                                                                    base = mix((_e2557 * _e2558), _e2560.xyz, vec3(_e2562.w));
                                                                }
                                                            } else {
                                                                {
                                                                    let _e2566 = t0_;
                                                                    let _e2568 = rim_xml_tint;
                                                                    base = (_e2566.xyz * _e2568);
                                                                }
                                                            }
                                                        }
                                                    }
                                                } else {
                                                    {
                                                        let _e2570 = rim_paint;
                                                        base = _e2570;
                                                    }
                                                }
                                                let _e2571 = kIsGlassBlend;
                                                let _e2572 = flags;
                                                let _e2577 = wblur;
                                                if ((_e2571 && ((_e2572 & kFlagHasBlurMesh) != 0u)) && (_e2577 > 0.35f)) {
                                                    {
                                                        let _e2584 = wblur;
                                                        alpha_2 = clamp((1f - smoothstep(0.35f, 0.85f, _e2584)), 0f, 1f);
                                                        is_fading_spoke = true;
                                                    }
                                                }
                                                let _e2591 = kAllowOpaqueMats;
                                                let _e2594 = kIsInstPass;
                                                let _e2597 = flags;
                                                let _e2602 = wblur;
                                                let _e2606 = flags;
                                                if (((((_e2591 && !(kMobileFast)) && !(_e2594)) && ((_e2597 & kFlagHasBlurMesh) == 0u)) && (_e2602 > 0.01f)) && ((_e2606 & kFlagNoSlot0_) == 0u)) {
                                                    {
                                                        let _e2611 = v_uv0_1;
                                                        duv_1 = (_e2611 - vec2(0.5f));
                                                        let _e2616 = base;
                                                        acc = _e2616;
                                                        let _e2618 = wblur;
                                                        span = (_e2618 * 0.52f);
                                                        loop {
                                                            let _e2625 = k_1;
                                                            if !((_e2625 <= 3i)) {
                                                                break;
                                                            }
                                                            {
                                                                let _e2632 = k_1;
                                                                if (_e2632 == 0i) {
                                                                    continue;
                                                                }
                                                                let _e2635 = k_1;
                                                                let _e2637 = span;
                                                                a_3 = (f32(_e2635) * (_e2637 / 3f));
                                                                let _e2642 = a_3;
                                                                ca = cos(_e2642);
                                                                let _e2645 = a_3;
                                                                sa = sin(_e2645);
                                                                let _e2650 = ca;
                                                                let _e2651 = duv_1;
                                                                let _e2654 = sa;
                                                                let _e2655 = duv_1;
                                                                let _e2659 = sa;
                                                                let _e2660 = duv_1;
                                                                let _e2663 = ca;
                                                                let _e2664 = duv_1;
                                                                ruv = (vec2(0.5f) + vec2<f32>(((_e2650 * _e2651.x) - (_e2654 * _e2655.y)), ((_e2659 * _e2660.x) + (_e2663 * _e2664.y))));
                                                                let _e2671 = ruv;
                                                                let _e2672 = textureSample(slot0_tex, slot0_smp, _e2671);
                                                                s0_1 = _e2672;
                                                                let _e2674 = is_brake_or_hub;
                                                                if _e2674 {
                                                                    {
                                                                        let _e2675 = acc;
                                                                        let _e2676 = rim_default;
                                                                        let _e2677 = s0_1;
                                                                        let _e2679 = s0_1;
                                                                        acc = (_e2675 + mix(_e2676, _e2677.xyz, vec3(_e2679.w)));
                                                                    }
                                                                } else {
                                                                    let _e2684 = is_rim_painted;
                                                                    if _e2684 {
                                                                        {
                                                                            let _e2685 = s0_1;
                                                                            sluma = clamp(((dot(_e2685.xyz, vec3<f32>(0.2126f, 0.7152f, 0.0722f)) * 1.45f) + 0.12f), 0.2f, 1.15f);
                                                                            let _e2700 = acc;
                                                                            let _e2701 = rim_paint;
                                                                            let _e2702 = sluma;
                                                                            let _e2704 = s0_1;
                                                                            let _e2706 = s0_1;
                                                                            acc = (_e2700 + mix((_e2701 * _e2702), _e2704.xyz, vec3(_e2706.w)));
                                                                        }
                                                                    } else {
                                                                        {
                                                                            let _e2711 = acc;
                                                                            let _e2712 = s0_1;
                                                                            let _e2714 = rim_xml_tint;
                                                                            acc = (_e2711 + (_e2712.xyz * _e2714));
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                            continuing {
                                                                let _e2629 = k_1;
                                                                k_1 = (_e2629 + 1i);
                                                            }
                                                        }
                                                        let _e2717 = base;
                                                        let _e2718 = acc;
                                                        let _e2722 = wblur;
                                                        base = mix(_e2717, (_e2718 / vec3(7f)), vec3((_e2722 * 0.92f)));
                                                        let _e2727 = base;
                                                        let _e2728 = base;
                                                        let _e2737 = wblur;
                                                        base = mix(_e2727, (vec3(dot(_e2728, vec3<f32>(0.3f, 0.59f, 0.11f))) * 1.08f), vec3((_e2737 * 0.22f)));
                                                    }
                                                }
                                            }
                                        }
                                        let _e2742 = submat;
                                        if (_e2742 == 1u) {
                                            {
                                                metal = 0.94f;
                                                gloss = 0.96f;
                                                reflectivity = 0.72f;
                                            }
                                        } else {
                                            let _e2748 = submat;
                                            if (_e2748 == 2u) {
                                                {
                                                    metal = 0.2f;
                                                    gloss = 0.28f;
                                                    reflectivity = 0.04f;
                                                }
                                            } else {
                                                let _e2754 = submat;
                                                let _e2757 = submat;
                                                if ((_e2754 == 3u) || (_e2757 == 13u)) {
                                                    {
                                                        metal = 0.65f;
                                                        gloss = 0.52f;
                                                        reflectivity = 0.24f;
                                                    }
                                                } else {
                                                    let _e2764 = submat;
                                                    if (_e2764 == 14u) {
                                                        {
                                                            metal = 0.35f;
                                                            gloss = 0.24f;
                                                            reflectivity = 0.06f;
                                                        }
                                                    } else {
                                                        let _e2770 = submat;
                                                        if (_e2770 == 4u) {
                                                            {
                                                                metal = 0.72f;
                                                                gloss = 0.7f;
                                                                reflectivity = 0.35f;
                                                            }
                                                        } else {
                                                            {
                                                                let _e2778 = wblur;
                                                                gloss = mix(0.8f, 0.9f, _e2778);
                                                                metal = 0.66f;
                                                                let _e2781 = kIsInstPass;
                                                                let _e2783 = frame;
                                                                let _e2789 = flags;
                                                                if ((!(_e2781) && (_e2783.rim_shader.w > 0.5f)) && ((_e2789 & kFlagInstanced) == 0u)) {
                                                                    let _e2795 = frame;
                                                                    let _e2799 = frame;
                                                                    local_107 = clamp(((0.42f * _e2795.rim_shader.y) * _e2799.rim_shader.z), 0.08f, 0.9f);
                                                                } else {
                                                                    local_107 = 0.42f;
                                                                }
                                                                let _e2808 = local_107;
                                                                reflectivity = _e2808;
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                } else {
                                    let _e2809 = kAllowOpaqueMats;
                                    let _e2810 = kIsGlassBlend;
                                    let _e2812 = klass;
                                    if ((_e2809 || _e2810) && (_e2812 == kChrome)) {
                                        {
                                            let _e2815 = draw;
                                            wblur_1 = clamp(_e2815.params.w, 0f, 1f);
                                            let _e2822 = kAllowOpaqueMats;
                                            let _e2823 = kIsGlassBlend;
                                            if (_e2822 || _e2823) {
                                                {
                                                    let _e2825 = kIsGlassBlend;
                                                    let _e2826 = flags;
                                                    let _e2831 = wblur_1;
                                                    if ((_e2825 && ((_e2826 & kFlagHasBlurMesh) != 0u)) && (_e2831 > 0.35f)) {
                                                        {
                                                            let _e2838 = wblur_1;
                                                            alpha_2 = clamp((1f - smoothstep(0.35f, 0.85f, _e2838)), 0f, 1f);
                                                            is_fading_spoke = true;
                                                        }
                                                    }
                                                    let _e2845 = kAllowOpaqueMats;
                                                    let _e2848 = kIsInstPass;
                                                    let _e2851 = flags;
                                                    let _e2856 = wblur_1;
                                                    let _e2860 = flags;
                                                    if (((((_e2845 && !(kMobileFast)) && !(_e2848)) && ((_e2851 & kFlagHasBlurMesh) == 0u)) && (_e2856 > 0.01f)) && ((_e2860 & kFlagNoSlot0_) == 0u)) {
                                                        {
                                                            let _e2865 = v_uv0_1;
                                                            duv_2 = (_e2865 - vec2(0.5f));
                                                            let _e2870 = t0_;
                                                            acc_1 = _e2870.xyz;
                                                            let _e2873 = wblur_1;
                                                            span_1 = (_e2873 * 0.52f);
                                                            loop {
                                                                let _e2880 = k_2;
                                                                if !((_e2880 <= 3i)) {
                                                                    break;
                                                                }
                                                                {
                                                                    let _e2887 = k_2;
                                                                    if (_e2887 == 0i) {
                                                                        continue;
                                                                    }
                                                                    let _e2890 = k_2;
                                                                    let _e2892 = span_1;
                                                                    a_4 = (f32(_e2890) * (_e2892 / 3f));
                                                                    let _e2897 = a_4;
                                                                    ca_1 = cos(_e2897);
                                                                    let _e2900 = a_4;
                                                                    sa_1 = sin(_e2900);
                                                                    let _e2905 = ca_1;
                                                                    let _e2906 = duv_2;
                                                                    let _e2909 = sa_1;
                                                                    let _e2910 = duv_2;
                                                                    let _e2914 = sa_1;
                                                                    let _e2915 = duv_2;
                                                                    let _e2918 = ca_1;
                                                                    let _e2919 = duv_2;
                                                                    ruv_1 = (vec2(0.5f) + vec2<f32>(((_e2905 * _e2906.x) - (_e2909 * _e2910.y)), ((_e2914 * _e2915.x) + (_e2918 * _e2919.y))));
                                                                    let _e2926 = acc_1;
                                                                    let _e2927 = ruv_1;
                                                                    let _e2928 = textureSample(slot0_tex, slot0_smp, _e2927);
                                                                    acc_1 = (_e2926 + _e2928.xyz);
                                                                }
                                                                continuing {
                                                                    let _e2884 = k_2;
                                                                    k_2 = (_e2884 + 1i);
                                                                }
                                                            }
                                                            let _e2931 = base;
                                                            let _e2932 = acc_1;
                                                            let _e2936 = wblur_1;
                                                            base = mix(_e2931, (_e2932 / vec3(7f)), vec3((_e2936 * 0.88f)));
                                                        }
                                                    }
                                                }
                                            }
                                            let _e2941 = submat;
                                            if (_e2941 == 24u) {
                                                {
                                                    let _e2944 = flags;
                                                    if ((_e2944 & kFlagSlot1_) != 0u) {
                                                        let _e2948 = t1_;
                                                        local_108 = (_e2948.xyz * 0.55f);
                                                    } else {
                                                        local_108 = vec3<f32>(0.32f, 0.33f, 0.35f);
                                                    }
                                                    let _e2957 = local_108;
                                                    base = _e2957;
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
                                        let _e2964 = kAllowOpaqueMats;
                                        let _e2965 = klass;
                                        if (_e2964 && (_e2965 == kWorld)) {
                                            {
                                                let _e2968 = draw_tint;
                                                base = _e2968.xyz;
                                                reflectivity = 0.02f;
                                                gloss = 0.05f;
                                            }
                                        } else {
                                            let _e2972 = kAllowOpaqueMats;
                                            let _e2973 = klass;
                                            if (_e2972 && (_e2973 == kCarbon)) {
                                                {
                                                    let _e2976 = flags;
                                                    if ((_e2976 & kFlagSlot1_) != 0u) {
                                                        let _e2980 = t1_;
                                                        local_109 = _e2980.w;
                                                    } else {
                                                        local_109 = 0.5f;
                                                    }
                                                    let _e2984 = local_109;
                                                    cf_weave = _e2984;
                                                    let _e2990 = cf_weave;
                                                    base = mix(vec3(0.015f), vec3(0.055f), vec3(_e2990));
                                                    is_clearcoat = true;
                                                    coat_uses_smooth_normal = true;
                                                    let _e2995 = submat;
                                                    if (_e2995 == 25u) {
                                                        local_110 = 0.05f;
                                                    } else {
                                                        local_110 = 0.12f;
                                                    }
                                                    let _e3001 = local_110;
                                                    paint_metallic = _e3001;
                                                    paint_scale = 1f;
                                                    let _e3003 = submat;
                                                    if (_e3003 == 25u) {
                                                        local_111 = 0.03f;
                                                    } else {
                                                        local_111 = 0.06f;
                                                    }
                                                    let _e3009 = local_111;
                                                    reflectivity = _e3009;
                                                    let _e3010 = submat;
                                                    if (_e3010 == 25u) {
                                                        local_112 = 0.65f;
                                                    } else {
                                                        local_112 = 0.9f;
                                                    }
                                                    let _e3016 = local_112;
                                                    gloss = _e3016;
                                                }
                                            } else {
                                                let _e3017 = kAllowOpaqueMats;
                                                let _e3018 = klass;
                                                if (_e3017 && (_e3018 == kOpaque)) {
                                                    {
                                                        let _e3021 = flags;
                                                        if ((_e3021 & kFlagGrille) != 0u) {
                                                            {
                                                                gloss = 0.25f;
                                                                reflectivity = 0.04f;
                                                            }
                                                        } else {
                                                            let _e3027 = flags;
                                                            if ((_e3027 & kFlagFlat) != 0u) {
                                                                {
                                                                    gloss = 0.15f;
                                                                    reflectivity = 0.03f;
                                                                }
                                                            } else {
                                                                let _e3033 = submat;
                                                                if (_e3033 == 26u) {
                                                                    {
                                                                        let _e3036 = flags;
                                                                        if ((_e3036 & kFlagNoSlot0_) == 0u) {
                                                                            let _e3040 = t0_;
                                                                            local_113 = _e3040.xyz;
                                                                        } else {
                                                                            local_113 = vec3(0.75f);
                                                                        }
                                                                        let _e3045 = local_113;
                                                                        base = _e3045;
                                                                        metal = 0.82f;
                                                                        gloss = 0.9f;
                                                                        reflectivity = 0.65f;
                                                                        diffuse_scale = 0.3f;
                                                                    }
                                                                } else {
                                                                    let _e3050 = submat;
                                                                    if (_e3050 == 27u) {
                                                                        {
                                                                            let _e3053 = flags;
                                                                            if ((_e3053 & kFlagNoSlot0_) == 0u) {
                                                                                let _e3057 = t0_;
                                                                                local_114 = _e3057.xyz;
                                                                            } else {
                                                                                local_114 = vec3(0.4f);
                                                                            }
                                                                            let _e3062 = local_114;
                                                                            base = (_e3062 * 0.3f);
                                                                            metal = 0.45f;
                                                                            gloss = 0.5f;
                                                                            reflectivity = 0.12f;
                                                                        }
                                                                    } else {
                                                                        let _e3068 = submat;
                                                                        if (_e3068 == 28u) {
                                                                            {
                                                                                let _e3071 = flags;
                                                                                if ((_e3071 & kFlagNoSlot0_) != 0u) {
                                                                                    base = vec3<f32>(0.045f, 0.047f, 0.05f);
                                                                                } else {
                                                                                    let _e3081 = t0_;
                                                                                    let _e3083 = t0_;
                                                                                    let _e3087 = draw;
                                                                                    base = (mix(vec3(0f), _e3081.xyz, vec3(_e3083.w)) * _e3087.tint.xyz);
                                                                                }
                                                                                gloss = 0.18f;
                                                                                reflectivity = 0.03f;
                                                                            }
                                                                        } else {
                                                                            let _e3093 = submat;
                                                                            if (_e3093 == 29u) {
                                                                                {
                                                                                    let _e3096 = flags;
                                                                                    if ((_e3096 & kFlagNoSlot0_) == 0u) {
                                                                                        let _e3102 = t0_;
                                                                                        local_115 = mix(vec3(0.45f), clamp(_e3102.xyz, vec3(0f), vec3(1f)), vec3(0.55f));
                                                                                    } else {
                                                                                        local_115 = vec3(1f);
                                                                                    }
                                                                                    let _e3115 = local_115;
                                                                                    ao_r = _e3115;
                                                                                    let _e3121 = ao_r;
                                                                                    base = (vec3<f32>(0.55f, 0.02f, 0.02f) * _e3121);
                                                                                    gloss = 0.62f;
                                                                                    reflectivity = 0.045f;
                                                                                }
                                                                            } else {
                                                                                let _e3125 = submat;
                                                                                if (_e3125 == 18u) {
                                                                                    {
                                                                                        let _e3128 = flags;
                                                                                        if ((_e3128 & kFlagNoSlot0_) == 0u) {
                                                                                            let _e3134 = t0_;
                                                                                            local_116 = mix(vec3(0.35f), clamp(_e3134.xyz, vec3(0f), vec3(1f)), vec3(0.65f));
                                                                                        } else {
                                                                                            local_116 = vec3(1f);
                                                                                        }
                                                                                        let _e3147 = local_116;
                                                                                        ao = _e3147;
                                                                                        let _e3149 = flags;
                                                                                        if ((_e3149 & kFlagSlot1_) != 0u) {
                                                                                            let _e3157 = t1_;
                                                                                            local_117 = mix(vec3<f32>(0.028f, 0.03f, 0.033f), (_e3157.xyz * 0.35f), vec3(0.7f));
                                                                                        } else {
                                                                                            local_117 = vec3<f32>(0.028f, 0.03f, 0.033f);
                                                                                        }
                                                                                        let _e3169 = local_117;
                                                                                        uc = _e3169;
                                                                                        let _e3171 = uc;
                                                                                        let _e3172 = ao;
                                                                                        base = (_e3171 * _e3172);
                                                                                        gloss = 0.1f;
                                                                                        reflectivity = 0.02f;
                                                                                    }
                                                                                } else {
                                                                                    let _e3176 = flags;
                                                                                    if ((_e3176 & kFlagNoSlot0_) != 0u) {
                                                                                        {
                                                                                            base = vec3<f32>(0.04f, 0.042f, 0.046f);
                                                                                            gloss = 0.15f;
                                                                                            reflectivity = 0.025f;
                                                                                        }
                                                                                    } else {
                                                                                        let _e3186 = t0_;
                                                                                        let _e3190 = n_geom;
                                                                                        if ((_e3186.w < 0.1f) && (_e3190.y < -0.45f)) {
                                                                                            {
                                                                                                let _e3202 = t0_;
                                                                                                base = (vec3<f32>(0.03f, 0.032f, 0.035f) * mix(vec3(0.4f), clamp(_e3202.xyz, vec3(0f), vec3(1f)), vec3(0.6f)));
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
            let _e3215 = kAllowOpaqueMats;
            let _e3218 = kIsInstPass;
            let _e3222 = klass;
            let _e3224 = klass;
            let _e3227 = klass;
            let _e3230 = klass;
            let _e3233 = klass;
            let _e3235 = flags;
            if (((_e3215 && !(kCarClean)) && !((kMobileFast && _e3218))) && (((((_e3222 == kPaint) || (_e3224 == kOpaque)) || (_e3227 == kCarbon)) || (_e3230 == kRim)) || ((_e3233 == kLamp) && ((_e3235 & kFlagDamageMap) != 0u)))) {
                {
                    let _e3242 = kIsInstPass;
                    let _e3243 = flags;
                    inst_dd = (_e3242 || ((_e3243 & kFlagInstanced) != 0u));
                    let _e3249 = frame;
                    dmg_zones_v = _e3249.damage_zones;
                    let _e3252 = frame;
                    dmg_scratch_v = _e3252.damage_dirt.w;
                    let _e3256 = frame;
                    body_dirt_v = _e3256.damage_dirt.x;
                    let _e3260 = inst_dd;
                    if _e3260 {
                        {
                            let _e3261 = v_instance_1;
                            let _e3263 = global.car_instances[_e3261];
                            zbits = u32(round(max(_e3263.pad.y, 0f)));
                            let _e3271 = zbits;
                            let _e3275 = zbits;
                            let _e3281 = zbits;
                            let _e3287 = zbits;
                            dmg_zones_v = (vec4<f32>(f32((_e3271 & 63u)), f32(((_e3275 >> 6u) & 63u)), f32(((_e3281 >> 12u) & 63u)), f32(((_e3287 >> 18u) & 63u))) * 0.015873017f);
                            let _e3298 = v_instance_1;
                            let _e3300 = global.car_instances[_e3298];
                            dmg_scratch_v = clamp(_e3300.pad.z, 0f, 1f);
                            let _e3306 = v_instance_1;
                            let _e3308 = global.car_instances[_e3306];
                            dbits = u32(round(max(_e3308.pad.w, 0f)));
                            let _e3316 = dbits;
                            body_dirt_v = (f32((_e3316 & 255u)) * 0.003921569f);
                        }
                    }
                    let _e3326 = v_local_pos_1;
                    let _e3330 = dmg_zones_v;
                    z_front = (smoothstep(0.65f, 1.95f, -(_e3326.z)) * _e3330.x);
                    let _e3336 = v_local_pos_1;
                    let _e3339 = dmg_zones_v;
                    z_rear = (smoothstep(0.65f, 1.95f, _e3336.z) * _e3339.y);
                    let _e3345 = v_local_pos_1;
                    let _e3349 = dmg_zones_v;
                    x_left = (smoothstep(0.5f, 0.95f, -(_e3345.x)) * _e3349.z);
                    let _e3355 = v_local_pos_1;
                    let _e3358 = dmg_zones_v;
                    x_right = (smoothstep(0.5f, 0.95f, _e3355.x) * _e3358.w);
                    let _e3362 = z_front;
                    let _e3363 = z_rear;
                    let _e3365 = x_left;
                    let _e3366 = x_right;
                    local_dmg = clamp(max(max(_e3362, _e3363), max(_e3365, _e3366)), 0f, 1f);
                    let _e3373 = local_dmg;
                    let _e3376 = dmg_scratch_v;
                    if ((_e3373 > 0.02f) && (_e3376 > 0.01f)) {
                        {
                            let _e3380 = local_dmg;
                            let _e3381 = dmg_scratch_v;
                            dmg_amt = clamp((_e3380 * _e3381), 0f, 1f);
                            let _e3387 = kIsPlayerDrive;
                            let _e3389 = inst_dd;
                            if ((kMobileFast || _e3387) || _e3389) {
                                local_118 = 0.55f;
                            } else {
                                let _e3394 = v_local_pos_1;
                                let _e3398 = v_local_pos_1;
                                let _e3403 = v_local_pos_1;
                                let _e3408 = fbm(vec2<f32>(((_e3394.z * 7.5f) + (_e3398.x * 3f)), (_e3403.y * 22f)));
                                local_118 = smoothstep(0.48f, 0.84f, _e3408);
                            }
                            let _e3411 = local_118;
                            streak = _e3411;
                            let _e3420 = flags;
                            if ((_e3420 & kFlagDamageMap) != 0u) {
                                {
                                    let _e3424 = v_uv0_1;
                                    let _e3425 = textureSample(damage_map_tex, damage_map_smp, _e3424);
                                    dm = _e3425;
                                    let _e3427 = dm;
                                    let _e3429 = t0_;
                                    alpha_delta = clamp((_e3427.w - _e3429.w), 0f, 1f);
                                    let _e3438 = dm;
                                    let _e3440 = t0_;
                                    let _e3446 = t0_;
                                    let _e3448 = dm;
                                    opaque_delta = (smoothstep(0.08f, 0.35f, length((_e3438.xyz - _e3440.xyz))) * step(0.95f, min(_e3446.w, _e3448.w)));
                                    let _e3454 = alpha_delta;
                                    let _e3455 = opaque_delta;
                                    tex_dmg = max(_e3454, _e3455);
                                    let _e3458 = tex_dmg;
                                    let _e3461 = dmg_amt;
                                    let _e3466 = dmg_amt;
                                    scratch_mask = clamp(((_e3458 * smoothstep(0.02f, 0.55f, _e3461)) * (0.45f + (0.55f * _e3466))), 0f, 0.92f);
                                    let _e3473 = dm;
                                    dm_safe = min(_e3473.xyz, vec3(0.36f));
                                    let _e3489 = tex_dmg;
                                    bare_metal = mix(vec3<f32>(0.1f, 0.105f, 0.115f), vec3<f32>(0.28f, 0.3f, 0.33f), vec3(smoothstep(0.45f, 0.85f, _e3489)));
                                    let _e3494 = dm_safe;
                                    let _e3495 = bare_metal;
                                    let _e3498 = tex_dmg;
                                    dmg_col = mix(_e3494, _e3495, vec3((smoothstep(0.5f, 0.9f, _e3498) * 0.55f)));
                                }
                            } else {
                                {
                                    let _e3504 = v_uv0_1;
                                    let _e3507 = textureSample(shared_dirt_pattern_tex, shared_dirt_pattern_smp, (_e3504 * 4f));
                                    dp_4 = _e3507.xyz;
                                    let _e3510 = streak;
                                    let _e3511 = dmg_amt;
                                    scratch_mask = clamp(((_e3510 * _e3511) * 0.65f), 0f, 0.65f);
                                    let _e3522 = dp_4;
                                    dmg_col = mix(vec3<f32>(0.12f, 0.125f, 0.135f), min(_e3522, vec3(0.28f)), vec3(0.35f));
                                }
                            }
                            let _e3529 = base;
                            let _e3530 = dmg_col;
                            let _e3531 = scratch_mask;
                            base = mix(_e3529, _e3530, vec3(_e3531));
                            let _e3534 = gloss;
                            let _e3536 = scratch_mask;
                            gloss = mix(_e3534, 0.14f, (_e3536 * 0.85f));
                            let _e3540 = metal;
                            let _e3544 = scratch_mask;
                            metal = mix(_e3540, 0.45f, smoothstep(0.5f, 0.88f, _e3544));
                            let _e3547 = coat_mask;
                            let _e3549 = scratch_mask;
                            coat_mask = (_e3547 * (1f - (_e3549 * 0.92f)));
                        }
                    }
                    let _e3554 = body_dirt_v;
                    if (_e3554 > 0.01f) {
                        {
                            let _e3560 = v_local_pos_1;
                            low_mask = (1f - smoothstep(0.02f, 0.76f, _e3560.y));
                            let _e3565 = v_local_pos_1;
                            let _e3569 = v_local_pos_1;
                            let _e3573 = v_local_pos_1;
                            dirt_uv = ((_e3565.xz * 0.75f) + vec2<f32>((_e3569.y * 0.9f), (_e3573.y * 0.6f)));
                            let _e3580 = dirt_uv;
                            let _e3583 = textureSample(shared_dirt_pattern_tex, shared_dirt_pattern_smp, (_e3580 * 2.5f));
                            dpat = _e3583;
                            let _e3585 = inst_dd;
                            let _e3587 = frame;
                            has_car_dirt = (!(_e3585) && ((u32((max(_e3587.rim_tint_dirt.w, 0f) + 0.5f)) & 1u) != 0u));
                            let _e3605 = has_car_dirt;
                            let _e3606 = flags;
                            let _e3611 = klass;
                            let _e3614 = klass;
                            if (((_e3605 && ((_e3606 & kFlagNoSlot0_) == 0u)) && (_e3611 != kRim)) && (_e3614 != kCarbon)) {
                                {
                                    let _e3617 = v_uv0_1;
                                    let _e3618 = textureSample(shared_dirt_mask_tex, shared_dirt_mask_smp, _e3617);
                                    dmsk = _e3618;
                                    let _e3620 = dmsk;
                                    let _e3622 = dmsk;
                                    let _e3624 = dmsk;
                                    m_1 = clamp(max(_e3620.x, max(_e3622.y, _e3624.w)), 0.05f, 1f);
                                    let _e3631 = body_dirt_v;
                                    let _e3634 = low_mask;
                                    let _e3637 = m_1;
                                    dirt = clamp(((_e3631 * mix(0.45f, 1.05f, _e3634)) * _e3637), 0f, 0.9f);
                                }
                            } else {
                                {
                                    let _e3642 = dirt_uv;
                                    let _e3645 = textureSample(shared_dirt_mask_tex, shared_dirt_mask_smp, (_e3642 * 1.2f));
                                    dmsk_1 = _e3645;
                                    let _e3647 = dmsk_1;
                                    let _e3649 = dmsk_1;
                                    m_1 = clamp(max(_e3647.x, _e3649.w), 0.15f, 1f);
                                    let _e3655 = body_dirt_v;
                                    let _e3656 = low_mask;
                                    let _e3662 = m_1;
                                    dirt = clamp(((_e3655 * ((_e3656 * 0.85f) + 0.2f)) * _e3662), 0f, 0.88f);
                                }
                            }
                            let _e3671 = dpat;
                            mud_col = mix(vec3<f32>(0.18f, 0.12f, 0.075f), (_e3671.xyz * 0.45f), vec3(0.65f));
                            let _e3679 = base;
                            let _e3680 = mud_col;
                            let _e3681 = dirt;
                            base = mix(_e3679, _e3680, vec3(_e3681));
                            let _e3684 = gloss;
                            let _e3686 = dirt;
                            gloss = mix(_e3684, 0.08f, (_e3686 * 0.92f));
                            let _e3690 = metal;
                            let _e3692 = dirt;
                            metal = mix(_e3690, 0f, (_e3692 * 0.95f));
                            let _e3696 = coat_mask;
                            let _e3698 = dirt;
                            coat_mask = (_e3696 * (1f - (_e3698 * 0.95f)));
                        }
                    }
                }
            }
            let _e3705 = v_occlusion_1;
            occlusion = mix(0.35f, 1f, _e3705);
            let _e3708 = klass;
            let _e3710 = frame;
            ext_cabin = ((_e3708 == kInterior) && (_e3710.shadow_bias.y < 0.5f));
            let _e3717 = klass;
            let _e3719 = klass;
            let _e3722 = klass;
            let _e3724 = submat;
            if (((_e3717 == kInterior) || (_e3719 == kGauge)) || ((_e3722 == kChrome) && (_e3724 == 24u))) {
                {
                    let _e3729 = occlusion;
                    let _e3730 = ext_cabin;
                    if _e3730 {
                        local_119 = 0.44f;
                    } else {
                        local_119 = 0.72f;
                    }
                    let _e3734 = local_119;
                    occlusion = (_e3729 * _e3734);
                }
            }
            let _e3736 = frame;
            let _e3743 = safe_unit(_e3736.key_light.xyz, vec3<f32>(0f, 1f, 0f));
            key = _e3743;
            let _e3745 = view;
            let _e3746 = key;
            let _e3747 = safe_half_vec(_e3745, _e3746);
            h_6 = _e3747;
            let _e3749 = n_6;
            let _e3750 = h_6;
            nh_3 = clamp(dot(_e3749, _e3750), 0f, 1f);
            let _e3756 = n_6;
            let _e3757 = key;
            ndl = clamp(dot(_e3756, _e3757), 0f, 1f);
            let _e3763 = ext_cabin;
            if _e3763 {
                let _e3764 = ndl;
                ndl = (_e3764 * 0.16f);
            }
            let _e3783 = occlusion;
            occ_refl = _e3783;
            let _e3790 = frame;
            if (kDriveMode || (_e3790.drive.w > 0.5f)) {
                {
                    let _e3796 = frame;
                    let _e3799 = frame;
                    if (dot(_e3796.drive.xyz, _e3799.drive.xyz) > 0.000001f) {
                        let _e3805 = frame;
                        local_120 = normalize(_e3805.drive.xyz);
                    } else {
                        local_120 = vec3<f32>(0f, 1f, 0f);
                    }
                    let _e3814 = local_120;
                    up_3 = _e3814;
                    let _e3815 = frame;
                    if (_e3815.car_sun_color.w >= 0f) {
                        let _e3820 = frame;
                        local_122 = _e3820.car_sun_color.xyz;
                    } else {
                        let _e3823 = frame;
                        if (_e3823.sun_color.w >= 0f) {
                            let _e3828 = frame;
                            local_121 = (_e3828.sun_color.xyz * 0.48f);
                        } else {
                            local_121 = vec3<f32>(0.46536f, 0.401184f, 0.28032f);
                        }
                        let _e3844 = local_121;
                        local_122 = _e3844;
                    }
                    let _e3846 = local_122;
                    sun_col_1 = _e3846;
                    let _e3848 = frame;
                    if (_e3848.sun_color.w >= 0f) {
                        let _e3853 = frame;
                        local_123 = _e3853.car_light_top.xyz;
                    } else {
                        local_123 = kSkyColour;
                    }
                    let _e3857 = local_123;
                    sky_col = _e3857;
                    let _e3859 = frame;
                    if (_e3859.sun_color.w >= 0f) {
                        let _e3864 = frame;
                        local_124 = _e3864.car_light_bot.xyz;
                    } else {
                        local_124 = kGroundColour;
                    }
                    let _e3868 = local_124;
                    gnd_col_1 = _e3868;
                    let _e3870 = frame;
                    if (_e3870.track_light_color.w > 0.5f) {
                        let _e3875 = sun_col_1;
                        let _e3876 = frame;
                        sun_col_1 = (_e3875 * _e3876.track_light_color.xyz);
                    }
                    let _e3880 = frame;
                    if (_e3880.track_dark_color.w > 0.001f) {
                        {
                            let _e3885 = gnd_col_1;
                            let _e3886 = frame;
                            let _e3889 = frame;
                            gnd_col_1 = mix(_e3885, _e3886.track_dark_color.xyz, vec3(clamp(_e3889.track_dark_color.w, 0f, 1f)));
                        }
                    }
                    let _e3897 = frame;
                    if (_e3897.ground_color.w >= -0.5f) {
                        let _e3903 = frame;
                        local_125 = (_e3903.ground_color.xyz * 0.16f);
                    } else {
                        local_125 = vec3(0f);
                    }
                    let _e3911 = local_125;
                    world_gnd_bounce = _e3911;
                    let _e3913 = gnd_col_1;
                    let _e3914 = world_gnd_bounce;
                    let _e3915 = sky_col;
                    gnd_col_1 = max(_e3913, max(_e3914, min((_e3915 * 0.08f), vec3(0.018f))));
                    let _e3923 = frame;
                    if (_e3923.sun_color.w >= 0f) {
                        let _e3928 = frame;
                        local_126 = clamp(_e3928.sun_color.w, 0f, 1f);
                    } else {
                        let _e3934 = frame;
                        local_126 = clamp(_e3934.shadow.z, 0f, 1f);
                    }
                    let _e3941 = local_126;
                    shadow_scale = _e3941;
                    let _e3943 = kIsInstPass;
                    let _e3944 = kIsGlassBlend;
                    let _e3946 = flags;
                    fast_car_sh = (_e3943 || ((kMobileFast && _e3944) && ((_e3946 & kFlagInstanced) != 0u)));
                    let _e3953 = shadow_scale;
                    let _e3956 = ndl;
                    if ((_e3953 > 0.001f) && (_e3956 > 0f)) {
                        let _e3960 = v_position_1;
                        let _e3961 = n_geom;
                        let _e3962 = fast_car_sh;
                        let _e3963 = drive_shadow(_e3960, _e3961, _e3962);
                        local_127 = _e3963;
                    } else {
                        local_127 = 1f;
                    }
                    let _e3966 = local_127;
                    raw_lit = _e3966;
                    let _e3970 = ndl;
                    term_w = smoothstep(0.01f, 0.1f, _e3970);
                    let _e3975 = raw_lit;
                    let _e3976 = term_w;
                    let _e3978 = shadow_scale;
                    lit_2 = mix(1f, mix(1f, _e3975, _e3976), _e3978);
                    let _e3986 = n_6;
                    let _e3987 = key;
                    let _e3991 = shadow_scale;
                    sun_hemi = mix(1f, mix(0.56f, 1f, smoothstep(-0.25f, 0.25f, dot(_e3986, _e3987))), _e3991);
                    let _e3995 = n_6;
                    let _e3996 = up_3;
                    sh_u = clamp((0.5f + (0.5f * dot(_e3995, _e3996))), 0f, 1f);
                    if kMobileFast {
                        let _e4004 = sh_u;
                        let _e4005 = sh_u;
                        local_128 = (_e4004 * _e4005);
                    } else {
                        let _e4007 = sh_u;
                        local_128 = pow(_e4007, 1.85f);
                    }
                    let _e4011 = local_128;
                    sh_t = (_e4011 * 0.56f);
                    let _e4016 = lit_2;
                    let _e4017 = sun_hemi;
                    let _e4020 = shadow_scale;
                    let _e4022 = shadow_ambient_tint(((1f - (_e4016 * _e4017)) * _e4020));
                    sh_amb_tint = _e4022;
                    let _e4024 = frame;
                    if (_e4024.sun_color.w >= 0f) {
                        let _e4029 = frame;
                        local_129 = clamp(_e4029.car_light_top.w, 0.55f, 1.45f);
                    } else {
                        local_129 = 1f;
                    }
                    let _e4037 = local_129;
                    car_ibl_amb = _e4037;
                    let _e4039 = sun_col_1;
                    let _e4040 = ndl;
                    let _e4042 = lit_2;
                    let _e4046 = occlusion;
                    let _e4049 = gnd_col_1;
                    let _e4050 = sky_col;
                    let _e4051 = sh_t;
                    let _e4054 = occlusion;
                    let _e4056 = sh_amb_tint;
                    let _e4058 = sun_hemi;
                    let _e4060 = car_ibl_amb;
                    diffuse_light = ((((_e4039 * _e4040) * _e4042) * mix(0.6f, 1f, _e4046)) + ((((mix(_e4049, _e4050, vec3(_e4051)) * _e4054) * _e4056) * _e4058) * _e4060));
                    let _e4063 = kIsGlassBlend;
                    let _e4065 = flags;
                    skip_inst_glass_lights = ((kMobileFast && _e4063) && ((_e4065 & kFlagInstanced) != 0u));
                    if kMobileFast {
                        let _e4071 = kIsInstPass;
                        if _e4071 {
                            local_130 = 2i;
                        } else {
                            local_130 = 4i;
                        }
                        let _e4075 = local_130;
                        local_131 = _e4075;
                    } else {
                        local_131 = 24i;
                    }
                    let _e4078 = local_131;
                    hl_cap = _e4078;
                    let _e4080 = headlights;
                    let _e4086 = hl_cap;
                    hl_count = min(i32((_e4080.count_night.x + 0.5f)), _e4086);
                    let _e4089 = headlights;
                    hl_night = _e4089.count_night.y;
                    let _e4094 = skip_inst_glass_lights;
                    let _e4097 = hl_count;
                    let _e4101 = hl_night;
                    if kMobileFast {
                        local_132 = 0.02f;
                    } else {
                        local_132 = 0.004f;
                    }
                    let _e4105 = local_132;
                    let _e4109 = kIsInstPass;
                    let _e4112 = eye_dist;
                    if ((((!(kCarDayOnly) && !(_e4094)) && (_e4097 > 0i)) && (_e4101 > _e4105)) && ((!(kMobileFast) || !(_e4109)) || (_e4112 < 36f))) {
                        {
                            loop {
                                let _e4122 = i_3;
                                let _e4123 = hl_count;
                                if !((_e4122 < _e4123)) {
                                    break;
                                }
                                {
                                    let _e4129 = i_3;
                                    let _e4132 = headlights.beams[_e4129];
                                    origin = _e4132.origin_range.xyz;
                                    let _e4136 = i_3;
                                    let _e4139 = headlights.beams[_e4136];
                                    range = _e4139.origin_range.w;
                                    let _e4143 = v_position_1;
                                    let _e4144 = origin;
                                    to_p = (_e4143 - _e4144);
                                    let _e4147 = to_p;
                                    let _e4148 = to_p;
                                    d2_1 = dot(_e4147, _e4148);
                                    let _e4151 = d2_1;
                                    let _e4152 = range;
                                    let _e4153 = range;
                                    let _e4156 = d2_1;
                                    if ((_e4151 >= (_e4152 * _e4153)) || (_e4156 < 1.2f)) {
                                        continue;
                                    }
                                    let _e4160 = i_3;
                                    let _e4163 = headlights.beams[_e4160];
                                    bdir = _e4163.dir_power.xyz;
                                    let _e4167 = to_p;
                                    let _e4168 = bdir;
                                    if (dot(_e4167, _e4168) <= 0.35f) {
                                        continue;
                                    }
                                    let _e4172 = i_3;
                                    let _e4175 = headlights.beams[_e4172];
                                    let _e4177 = v_position_1;
                                    c_10 = (_e4175.proj * vec4<f32>(_e4177.x, _e4177.y, _e4177.z, 1f));
                                    let _e4185 = c_10;
                                    if (_e4185.w <= 0.1f) {
                                        continue;
                                    }
                                    let _e4189 = c_10;
                                    let _e4191 = c_10;
                                    buv = (((_e4189.xy / vec2(_e4191.w)) * 0.5f) + vec2(0.5f));
                                    let _e4201 = buv;
                                    let _e4205 = buv;
                                    let _e4210 = buv;
                                    let _e4215 = buv;
                                    if ((((_e4201.x <= 0f) || (_e4205.x >= 1f)) || (_e4210.y <= 0f)) || (_e4215.y >= 1f)) {
                                        continue;
                                    }
                                    let _e4220 = buv;
                                    let _e4221 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e4220);
                                    ck = _e4221;
                                    let _e4223 = ck;
                                    let _e4225 = ck;
                                    let _e4228 = ck;
                                    let _e4231 = ck;
                                    pattern = (max(max(_e4223.x, _e4225.y), _e4228.z) * max(_e4231.w, 0.25f));
                                    let _e4237 = d2_1;
                                    dist = sqrt(_e4237);
                                    let _e4241 = dist;
                                    let _e4242 = range;
                                    att = pow(clamp(f32((1f - (_e4241 / _e4242))), 0f, 1f), 1.45f);
                                    let _e4254 = buv;
                                    let _e4261 = buv;
                                    let _e4269 = buv;
                                    let _e4277 = buv;
                                    edge_1 = (((smoothstep(0f, 0.08f, f32(_e4254.x)) * (1f - smoothstep(0.92f, 1f, f32(_e4261.x)))) * smoothstep(0f, 0.08f, f32(_e4269.y))) * (1f - smoothstep(0.92f, 1f, f32(_e4277.y))));
                                    let _e4284 = n_6;
                                    let _e4285 = to_p;
                                    let _e4287 = dist;
                                    facing = max(dot(_e4284, vec3<f32>((-(_e4285) / vec3(_e4287)))), 0f);
                                    let _e4295 = hl_sum;
                                    let _e4296 = i_3;
                                    let _e4299 = headlights.beams[_e4296];
                                    let _e4302 = pattern;
                                    let _e4304 = att;
                                    let _e4306 = edge_1;
                                    let _e4308 = facing;
                                    let _e4310 = i_3;
                                    let _e4313 = headlights.beams[_e4310];
                                    hl_sum = (_e4295 + (((((_e4299.color.xyz * _e4302) * _e4304) * _e4306) * _e4308) * _e4313.dir_power.w));
                                }
                                continuing {
                                    let _e4126 = i_3;
                                    i_3 = (_e4126 + 1i);
                                }
                            }
                            let _e4318 = diffuse_light;
                            let _e4319 = hl_sum;
                            let _e4320 = hl_night;
                            diffuse_light = (_e4318 + ((_e4319 * _e4320) * 0.85f));
                        }
                    }
                    if kMobileFast {
                        local_133 = 2i;
                    } else {
                        local_133 = 6i;
                    }
                    let _e4328 = local_133;
                    dyn_cap = _e4328;
                    let _e4330 = frame;
                    let _e4337 = dyn_cap;
                    dyn_count = clamp(i32((_e4330.dyn_light_meta.x + 0.5f)), 0i, _e4337);
                    let _e4341 = skip_inst_glass_lights;
                    let _e4344 = dyn_count;
                    if ((!(kCarDayOnly) && !(_e4341)) && (_e4344 > 0i)) {
                        {
                            let _e4353 = gloss;
                            let _e4355 = geom_spec_var;
                            let _e4356 = spec_aa_power(mix(12f, 220f, _e4353), _e4355);
                            std_pow = f32(_e4356);
                            let _e4362 = geom_spec_var;
                            dyn_coat_alpha = sqrt(clamp((0.0081f + _e4362), 0.0001f, 0.9f));
                            let _e4369 = frame;
                            if (_e4369.ground_color.w >= -0.5f) {
                                local_134 = 1f;
                            } else {
                                local_134 = 0f;
                            }
                            let _e4378 = local_134;
                            let _e4381 = up_3;
                            let _e4382 = key;
                            let _e4387 = frame;
                            day_sun_k = ((_e4378 * smoothstep(0.06f, 0.3f, dot(_e4381, _e4382))) * (1f - clamp(_e4387.sky_color.w, 0f, 1f)));
                            loop {
                                let _e4398 = i_4;
                                let _e4399 = dyn_count;
                                if !((_e4398 < _e4399)) {
                                    break;
                                }
                                {
                                    let _e4405 = i_4;
                                    let _e4408 = frame.dyn_light_pos[_e4405];
                                    lpos = _e4408.xyz;
                                    let _e4411 = i_4;
                                    let _e4414 = frame.dyn_light_pos[_e4411];
                                    radius_1 = max(_e4414.w, 0.5f);
                                    let _e4419 = lpos;
                                    let _e4420 = v_position_1;
                                    to_l = (_e4419 - _e4420);
                                    let _e4423 = to_l;
                                    let _e4424 = to_l;
                                    d2_2 = dot(_e4423, _e4424);
                                    let _e4427 = radius_1;
                                    let _e4428 = radius_1;
                                    r2_1 = (_e4427 * _e4428);
                                    let _e4431 = d2_2;
                                    let _e4432 = r2_1;
                                    let _e4434 = d2_2;
                                    if ((_e4431 >= _e4432) || (_e4434 < 0.0001f)) {
                                        continue;
                                    }
                                    let _e4438 = d2_2;
                                    dist_1 = sqrt(_e4438);
                                    let _e4441 = to_l;
                                    let _e4442 = dist_1;
                                    L = vec3<f32>((_e4441 / vec3(_e4442)));
                                    let _e4447 = n_6;
                                    let _e4448 = L;
                                    ndl_l = max(dot(_e4447, _e4448), 0f);
                                    let _e4453 = ndl_l;
                                    if (_e4453 <= 0.001f) {
                                        continue;
                                    }
                                    let _e4456 = d2_2;
                                    let _e4457 = r2_1;
                                    ratio = f32((_e4456 / _e4457));
                                    let _e4462 = ratio;
                                    let _e4463 = ratio;
                                    win = clamp((1f - (_e4462 * _e4463)), 0f, 1f);
                                    let _e4470 = win;
                                    let _e4471 = win;
                                    let _e4475 = d2_2;
                                    att_1 = ((_e4470 * _e4471) / f32((1f + (0.28f * _e4475))));
                                    let _e4481 = i_4;
                                    let _e4484 = frame.dyn_light_col[_e4481];
                                    raw_lc = _e4484.xyz;
                                    let _e4487 = raw_lc;
                                    let _e4489 = raw_lc;
                                    let _e4494 = raw_lc;
                                    let _e4496 = raw_lc;
                                    is_red_brake = ((_e4487.x > (_e4489.y * 4.5f)) && (_e4494.x > (_e4496.z * 6f)));
                                    let _e4503 = is_red_brake;
                                    if _e4503 {
                                        let _e4506 = day_sun_k;
                                        local_135 = mix(1f, 0.05f, _e4506);
                                    } else {
                                        let _e4510 = day_sun_k;
                                        local_135 = mix(1f, 0.65f, _e4510);
                                    }
                                    let _e4513 = local_135;
                                    dyn_day_atten = _e4513;
                                    let _e4515 = raw_lc;
                                    let _e4516 = att_1;
                                    let _e4517 = dyn_day_atten;
                                    lcol = (_e4515 * (_e4516 * _e4517));
                                    let _e4521 = i_4;
                                    let _e4524 = frame.dyn_light_col[_e4521];
                                    spec_s = max(_e4524.w, 0f);
                                    let _e4529 = dyn_diff;
                                    let _e4530 = lcol;
                                    let _e4531 = ndl_l;
                                    dyn_diff = (_e4529 + (_e4530 * _e4531));
                                    if !(kMobileFast) {
                                        {
                                            let _e4535 = L;
                                            let _e4536 = view;
                                            let _e4537 = safe_half_vec(_e4535, _e4536);
                                            H_l = _e4537;
                                            let _e4539 = n_6;
                                            let _e4540 = H_l;
                                            nh_l = clamp(dot(_e4539, _e4540), 0f, 1f);
                                            let _e4546 = dyn_spec_coat;
                                            let _e4547 = lcol;
                                            let _e4548 = nh_l;
                                            let _e4549 = dyn_coat_alpha;
                                            let _e4550 = ggx_d(_e4548, _e4549);
                                            let _e4555 = ndl_l;
                                            let _e4557 = spec_s;
                                            dyn_spec_coat = (_e4546 + (((_e4547 * f32((_e4550 * 0.045f))) * _e4555) * _e4557));
                                            let _e4560 = dyn_spec_std;
                                            let _e4561 = lcol;
                                            let _e4562 = nh_l;
                                            let _e4563 = std_pow;
                                            let _e4564 = safe_spec_pow(_e4562, _e4563);
                                            let _e4567 = std_pow;
                                            let _e4573 = ndl_l;
                                            let _e4575 = gloss;
                                            let _e4577 = spec_s;
                                            dyn_spec_std = (_e4560 + (((((_e4561 * f32(_e4564)) * ((_e4567 + 8f) * 0.035f)) * _e4573) * _e4575) * _e4577));
                                        }
                                    }
                                }
                                continuing {
                                    let _e4402 = i_4;
                                    i_4 = (_e4402 + 1i);
                                }
                            }
                            let _e4580 = diffuse_light;
                            let _e4581 = dyn_diff;
                            diffuse_light = (_e4580 + _e4581);
                        }
                    }
                    let _e4583 = sun_col_1;
                    direct_col = _e4583;
                    let _e4584 = klass;
                    let _e4586 = submat;
                    if ((_e4584 == kChrome) && (_e4586 != 24u)) {
                        local_136 = 0.5f;
                    } else {
                        local_136 = 0.3f;
                    }
                    let _e4593 = local_136;
                    damp = _e4593;
                    let _e4595 = occlusion;
                    let _e4596 = damp;
                    let _e4598 = lit_2;
                    let _e4599 = sun_hemi;
                    occ_refl = (_e4595 * mix(_e4596, 1f, (_e4598 * _e4599)));
                }
            } else {
                {
                    let _e4603 = frame;
                    fill = normalize(_e4603.fill_light.xyz);
                    let _e4608 = n_6;
                    let _e4610 = env(_e4608, 6f);
                    let _e4611 = frame;
                    let _e4615 = occlusion;
                    let _e4617 = frame;
                    let _e4620 = ndl;
                    let _e4624 = occlusion;
                    let _e4627 = frame;
                    let _e4630 = n_6;
                    let _e4631 = fill;
                    let _e4636 = occlusion;
                    let _e4639 = frame;
                    diffuse_light = (((_e4610 * _e4611.tint_light.xyz) * _e4615) + ((((_e4617.key_light.w * _e4620) * mix(0.5f, 1f, _e4624)) + ((_e4627.fill_light.w * max(dot(_e4630, _e4631), 0f)) * _e4636)) * _e4639.tint_light.xyz));
                    let _e4644 = frame;
                    let _e4647 = frame;
                    direct_col = (_e4644.key_light.w * _e4647.tint_light.xyz);
                }
            }
            let _e4654 = flags;
            if ((kCarPassMode == 0i) && ((_e4654 & kFlagMirror) != 0u)) {
                {
                    let _e4659 = frame;
                    let _e4664 = draw;
                    let _e4670 = draw;
                    if (((_e4659.shadow_far_bias.w > 0.5f) && (_e4664.uv1_.y > 0f)) && (_e4670.uv1_.w > 0f)) {
                        {
                            let _e4680 = submat;
                            if (_e4680 == 10u) {
                                {
                                    u_lo = 0.004f;
                                    u_hi = 0.329f;
                                }
                            } else {
                                let _e4685 = submat;
                                if (_e4685 == 12u) {
                                    {
                                        u_lo = 0.671f;
                                        u_hi = 0.996f;
                                    }
                                }
                            }
                            let _e4690 = draw;
                            mir_mode = u32((max(_e4690.params.w, 0f) + 0.5f));
                            let _e4703 = mir_mode;
                            if ((_e4703 & 1u) != 0u) {
                                {
                                    let _e4708 = v_uv0_1;
                                    let _e4710 = draw;
                                    let _e4714 = draw;
                                    u_loc = clamp(((_e4708.x - _e4710.uv1_.x) * _e4714.uv1_.y), 0f, 1f);
                                    let _e4721 = mir_mode;
                                    if ((_e4721 & 2u) != 0u) {
                                        let _e4727 = u_loc;
                                        u_loc = (1f - _e4727);
                                    }
                                    let _e4729 = v_uv0_1;
                                    let _e4731 = draw;
                                    let _e4735 = draw;
                                    v_loc = clamp(((_e4729.y - _e4731.uv1_.z) * _e4735.uv1_.w), 0f, 1f);
                                    let _e4742 = mir_mode;
                                    if ((_e4742 & 4u) != 0u) {
                                        let _e4748 = v_loc;
                                        v_loc = (1f - _e4748);
                                    }
                                }
                            } else {
                                {
                                    let _e4750 = v_position_1;
                                    let _e4752 = draw;
                                    let _e4756 = draw;
                                    u_loc = clamp(((_e4750.x - _e4752.uv1_.x) * _e4756.uv1_.y), 0f, 1f);
                                    let _e4764 = v_position_1;
                                    let _e4766 = draw;
                                    let _e4770 = draw;
                                    v_loc = clamp((1f - ((_e4764.y - _e4766.uv1_.z) * _e4770.uv1_.w)), 0f, 1f);
                                }
                            }
                            let _e4778 = u_lo;
                            let _e4779 = u_hi;
                            let _e4781 = u_loc;
                            let _e4784 = v_loc;
                            muv_3 = vec2<f32>(mix(_e4778, _e4779, (1f - _e4781)), clamp(_e4784, 0.01f, 0.99f));
                            let _e4790 = muv_3;
                            let _e4791 = textureSample(mirror_map_tex, mirror_map_smp, _e4790);
                            colour_2 = (_e4791.xyz * 0.92f);
                        }
                    } else {
                        {
                            let _e4795 = r;
                            let _e4797 = env(_e4795, 0.25f);
                            colour_2 = (_e4797 * 0.85f);
                        }
                    }
                    alpha_2 = 1f;
                }
            } else {
                let _e4801 = kAllowOpaqueMats;
                let _e4802 = is_clearcoat;
                if (_e4801 && _e4802) {
                    {
                        let _e4804 = coat_uses_smooth_normal;
                        if _e4804 {
                            let _e4805 = n_smooth;
                            local_137 = _e4805;
                        } else {
                            let _e4806 = n_6;
                            local_137 = _e4806;
                        }
                        let _e4808 = local_137;
                        n_coat = _e4808;
                        let _e4812 = kIsInstPass;
                        let _e4815 = coat_uses_smooth_normal;
                        let _e4818 = frame;
                        let _e4824 = eye_dist;
                        let _e4828 = coat_mask;
                        if ((((((kEnableCarDetail && !(kEnvProbe)) && !(_e4812)) && !(_e4815)) && (_e4818.phase_b_params.x > 0.5f)) && (_e4824 < 4f)) && (_e4828 > 0.05f)) {
                            {
                                let _e4835 = eye_dist;
                                let _e4838 = coat_mask;
                                peel_fade = ((1f - smoothstep(1.8f, 4f, _e4835)) * _e4838);
                                let _e4841 = n_6;
                                an_p = abs(_e4841);
                                let _e4844 = an_p;
                                let _e4846 = an_p;
                                let _e4849 = an_p;
                                let _e4851 = an_p;
                                if ((_e4844.y >= _e4846.x) && (_e4849.y >= _e4851.z)) {
                                    let _e4855 = v_local_pos_1;
                                    local_139 = _e4855.xz;
                                } else {
                                    let _e4857 = an_p;
                                    let _e4859 = an_p;
                                    if (_e4857.x >= _e4859.z) {
                                        let _e4862 = v_local_pos_1;
                                        local_138 = _e4862.zy;
                                    } else {
                                        let _e4864 = v_local_pos_1;
                                        local_138 = _e4864.xy;
                                    }
                                    let _e4867 = local_138;
                                    local_139 = _e4867;
                                }
                                let _e4869 = local_139;
                                puv = _e4869;
                                let _e4871 = puv;
                                gp_1 = (_e4871 * 115f);
                                let _e4875 = gp_1;
                                let _e4876 = vnoise(_e4875);
                                p0_ = _e4876;
                                let _e4878 = gp_1;
                                let _e4883 = vnoise((_e4878 + vec2<f32>(0.35f, 0f)));
                                let _e4884 = p0_;
                                let _e4886 = gp_1;
                                let _e4891 = vnoise((_e4886 + vec2<f32>(0f, 0.35f)));
                                let _e4892 = p0_;
                                g_peel = vec2<f32>((_e4883 - _e4884), (_e4891 - _e4892));
                                let _e4896 = n_6;
                                let _e4897 = T_frame;
                                let _e4898 = g_peel;
                                let _e4901 = B_frame;
                                let _e4902 = g_peel;
                                let _e4907 = peel_fade;
                                n_coat = normalize((_e4896 + (((_e4897 * _e4898.x) + (_e4901 * _e4902.y)) * (0.045f * _e4907))));
                            }
                        }
                        let _e4912 = view;
                        let _e4914 = n_coat;
                        r_coat = reflect(-(_e4912), _e4914);
                        let _e4917 = n_coat;
                        let _e4918 = view;
                        nv_c = clamp(dot(_e4917, _e4918), 0f, 1f);
                        let _e4924 = n_coat;
                        let _e4925 = key;
                        nl_c = clamp(dot(_e4924, _e4925), 0f, 1f);
                        let _e4931 = n_coat;
                        let _e4932 = h_6;
                        nh_c = clamp(dot(_e4931, _e4932), 0f, 1f);
                        let _e4938 = kIsInstPass;
                        let _e4939 = flags;
                        is_inst = (_e4938 || ((_e4939 & kFlagInstanced) != 0u));
                        let _e4951 = klass;
                        if (_e4951 == kCarbon) {
                            {
                                p_fidx = 1.95f;
                                let _e4954 = submat;
                                if (_e4954 == 25u) {
                                    local_140 = 0.25f;
                                } else {
                                    local_140 = 0.85f;
                                }
                                let _e4960 = local_140;
                                p_fscl = _e4960;
                                p_cube = 1f;
                            }
                        } else {
                            let _e4962 = is_inst;
                            if !(_e4962) {
                                {
                                    let _e4964 = frame;
                                    p_fidx = clamp(_e4964.paint_shader_a.x, 1f, 5f);
                                    let _e4970 = frame;
                                    p_fscl = clamp(_e4970.paint_shader_a.y, 0f, 1.5f);
                                    let _e4976 = frame;
                                    p_cube = clamp(_e4976.paint_shader_a.z, 0f, 2f);
                                }
                            }
                        }
                        let _e4982 = klass;
                        let _e4984 = p_fidx;
                        let _e4987 = p_fscl;
                        is_factory_matte = ((_e4982 != kCarbon) && ((_e4984 <= 1.25f) && (_e4987 <= 0.3f)));
                        let _e4992 = p_fidx;
                        let _e4995 = p_fidx;
                        f0_ratio = ((_e4992 - 1f) / (_e4995 + 1f));
                        let _e5000 = f0_ratio;
                        let _e5001 = f0_ratio;
                        let _e5003 = is_factory_matte;
                        if _e5003 {
                            local_141 = 0.004f;
                        } else {
                            local_141 = 0.038f;
                        }
                        let _e5007 = local_141;
                        F0_coat = clamp((_e5000 * _e5001), _e5007, 0.35f);
                        let _e5012 = nv_c;
                        omv_c = (1f - _e5012);
                        let _e5015 = omv_c;
                        let _e5016 = omv_c;
                        omv_c2_ = (_e5015 * _e5016);
                        let _e5020 = nl_c;
                        oml_c = (1f - _e5020);
                        let _e5023 = oml_c;
                        let _e5024 = oml_c;
                        oml_c2_ = (_e5023 * _e5024);
                        let _e5028 = is_factory_matte;
                        let _e5031 = frame;
                        if ((!(kMobileFast) && !(_e5028)) && (kDriveMode || (_e5031.drive.w > 0.5f))) {
                            let _e5038 = omv_c;
                            local_142 = pow(max(_e5038, 0f), 4.5f);
                        } else {
                            let _e5043 = omv_c2_;
                            let _e5044 = omv_c2_;
                            let _e5046 = omv_c;
                            local_142 = ((_e5043 * _e5044) * _e5046);
                        }
                        let _e5049 = local_142;
                        coat_fres_v = _e5049;
                        let _e5051 = F0_coat;
                        let _e5053 = F0_coat;
                        let _e5055 = p_fscl;
                        let _e5057 = coat_fres_v;
                        let _e5060 = F0_coat;
                        let _e5063 = coat_mask;
                        F_coat_v = (clamp((_e5051 + (((1f - _e5053) * _e5055) * _e5057)), _e5060, 0.9f) * _e5063);
                        let _e5066 = F0_coat;
                        let _e5068 = F0_coat;
                        let _e5070 = p_fscl;
                        let _e5072 = oml_c2_;
                        let _e5073 = oml_c2_;
                        let _e5075 = oml_c;
                        let _e5079 = F0_coat;
                        let _e5082 = coat_mask;
                        F_coat_l = (clamp((_e5066 + (((1f - _e5068) * _e5070) * ((_e5072 * _e5073) * _e5075))), _e5079, 0.9f) * _e5082);
                        let _e5087 = n_coat;
                        let _e5088 = up_3;
                        up_coat = smoothstep(0f, 0.6f, dot(_e5087, _e5088));
                        let _e5092 = klass;
                        let _e5094 = is_factory_matte;
                        if ((_e5092 == kPaint) && !(_e5094)) {
                            let _e5097 = frame;
                            local_143 = clamp(_e5097.mat_car_scales.x, 0.4f, 1.8f);
                        } else {
                            local_143 = 1f;
                        }
                        let _e5105 = local_143;
                        mat_cc_scale = _e5105;
                        let _e5107 = frame;
                        if (kDriveMode || (_e5107.drive.w > 0.5f)) {
                            let _e5115 = up_coat;
                            local_144 = mix(0.38f, 1.32f, _e5115);
                        } else {
                            local_144 = 0.72f;
                        }
                        let _e5119 = local_144;
                        let _e5120 = is_factory_matte;
                        if _e5120 {
                            let _e5123 = p_fscl;
                            local_145 = mix(0.18f, 0.65f, clamp((_e5123 / 0.3f), 0f, 1f));
                        } else {
                            local_145 = 1f;
                        }
                        let _e5132 = local_145;
                        let _e5134 = mat_cc_scale;
                        coat_env_scale = ((_e5119 * _e5132) * _e5134);
                        let _e5137 = is_factory_matte;
                        if _e5137 {
                            local_147 = 3.8f;
                        } else {
                            let _e5139 = klass;
                            let _e5141 = submat;
                            if ((_e5139 == kCarbon) && (_e5141 == 25u)) {
                                local_146 = 2.2f;
                            } else {
                                local_146 = 0.2f;
                            }
                            let _e5148 = local_146;
                            local_147 = _e5148;
                        }
                        let _e5150 = local_147;
                        let _e5151 = geom_spec_var;
                        coat_env_lod = clamp((_e5150 + (f32(_e5151) * 10f)), 0f, 5.5f);
                        let _e5160 = is_inst;
                        let _e5162 = eye_dist;
                        if ((kMobileFast && _e5160) && (_e5162 > 75f)) {
                            let _e5166 = frame;
                            let _e5169 = frame;
                            let _e5174 = up_coat;
                            let _e5179 = occ_refl;
                            let _e5181 = coat_env_scale;
                            local_148 = ((mix(_e5166.ground_color.xyz, _e5169.sky_color.xyz, vec3((0.35f + (0.65f * _e5174)))) * _e5179) * _e5181);
                        } else {
                            let _e5183 = r_coat;
                            let _e5184 = coat_env_lod;
                            let _e5185 = env(_e5183, _e5184);
                            let _e5186 = frame;
                            let _e5190 = occ_refl;
                            let _e5192 = coat_env_scale;
                            local_148 = (((_e5185 * _e5186.reflect_tint.xyz) * _e5190) * _e5192);
                        }
                        let _e5195 = local_148;
                        coat_refl = _e5195;
                        let _e5197 = is_factory_matte;
                        if _e5197 {
                            local_150 = 0.32f;
                        } else {
                            let _e5199 = klass;
                            let _e5201 = submat;
                            if ((_e5199 == kCarbon) && (_e5201 == 25u)) {
                                local_149 = 0.16f;
                            } else {
                                local_149 = 0.065f;
                            }
                            let _e5208 = local_149;
                            local_150 = _e5208;
                        }
                        let _e5210 = local_150;
                        coat_rough = _e5210;
                        let _e5212 = coat_rough;
                        let _e5213 = coat_rough;
                        let _e5215 = geom_spec_var;
                        coat_rough_aa = sqrt(clamp(((_e5212 * _e5213) + _e5215), 0.0001f, 0.92f));
                        let _e5222 = p_fscl;
                        let _e5223 = mat_cc_scale;
                        coat_spec_scale = clamp((_e5222 * _e5223), 0f, 1.5f);
                        let _e5229 = nh_c;
                        let _e5230 = coat_rough_aa;
                        let _e5231 = ggx_d(_e5229, _e5230);
                        let _e5235 = coat_spec_scale;
                        coat_ggx = ((f32(_e5231) * 0.022f) * _e5235);
                        let _e5240 = is_inst;
                        let _e5242 = klass;
                        let _e5245 = frame;
                        if ((!(_e5240) && (_e5242 != kCarbon)) && (_e5245.paint_shader_a.w > 0.001f)) {
                            {
                                let _e5251 = frame;
                                p1_raw = clamp(_e5251.paint_shader_d.z, 8f, 256f);
                                let _e5258 = p1_raw;
                                let _e5259 = geom_spec_var;
                                let _e5260 = spec_aa_power(_e5258, _e5259);
                                p1_aa = _e5260;
                                let _e5262 = p1_aa;
                                let _e5265 = p1_raw;
                                p1_e = clamp(((_e5262 + 2f) / (_e5265 + 2f)), 0.3f, 1f);
                                let _e5273 = nh_c;
                                let _e5274 = p1_aa;
                                let _e5275 = safe_spec_pow(_e5273, _e5274);
                                let _e5276 = p1_e;
                                let _e5279 = frame;
                                xml_spec1_ = ((f32((_e5275 * _e5276)) * _e5279.paint_shader_a.w) * 0.35f);
                            }
                        }
                        let _e5285 = direct_col;
                        let _e5286 = coat_ggx;
                        let _e5287 = xml_spec1_;
                        let _e5290 = nl_c;
                        let _e5292 = lit_2;
                        let _e5294 = dyn_spec_coat;
                        let _e5295 = coat_spec_scale;
                        let _e5298 = coat_mask;
                        coat_spec = (((((_e5285 * (_e5286 + _e5287)) * _e5290) * _e5292) + (_e5294 * _e5295)) * _e5298);
                        let _e5302 = F_coat_v;
                        let _e5305 = F_coat_l;
                        base_atten_direct = ((1f - _e5302) * (1f - _e5305));
                        let _e5310 = F_coat_v;
                        base_atten_ibl = (1f - _e5310);
                        let _e5315 = frame;
                        let _e5321 = klass;
                        if ((kDriveMode || (_e5315.drive.w > 0.5f)) && (_e5321 == kPaint)) {
                            {
                                let _e5328 = v_local_pos_1;
                                lower_ao = mix(0.62f, 1f, smoothstep(0.05f, 0.78f, _e5328.y));
                                let _e5335 = ndl;
                                let _e5336 = lit_2;
                                sun_face = mix(0.76f, 0.96f, clamp((_e5335 * _e5336), 0f, 1f));
                                let _e5343 = sun_face;
                                let _e5344 = lower_ao;
                                paint_drive_atten = (_e5343 * _e5344);
                            }
                        }
                        let _e5346 = base;
                        let _e5347 = paint_scale;
                        let _e5349 = paint_drive_atten;
                        let _e5351 = diffuse_light;
                        let _e5353 = base_atten_ibl;
                        basecoat = ((((_e5346 * _e5347) * _e5349) * _e5351) * _e5353);
                        let _e5356 = paint_metallic;
                        if (_e5356 > 0.01f) {
                            {
                                let _e5359 = coat_uses_smooth_normal;
                                if (kMobileFast && !(_e5359)) {
                                    let _e5362 = coat_refl;
                                    let _e5363 = p_cube;
                                    let _e5364 = coat_env_scale;
                                    local_151 = (_e5362 * (_e5363 / max(_e5364, 0.05f)));
                                } else {
                                    let _e5369 = r;
                                    let _e5371 = env(_e5369, 3.4f);
                                    let _e5372 = frame;
                                    let _e5376 = occ_refl;
                                    let _e5378 = p_cube;
                                    local_151 = (((_e5371 * _e5372.reflect_tint.xyz) * _e5376) * _e5378);
                                }
                                let _e5381 = local_151;
                                met_cube = _e5381;
                                let _e5383 = is_inst;
                                if _e5383 {
                                    local_152 = vec4<f32>(3f, 12f, 2f, 4f);
                                } else {
                                    let _e5389 = frame;
                                    local_152 = _e5389.paint_shader_b;
                                }
                                let _e5392 = local_152;
                                ps_b = _e5392;
                                let _e5394 = ps_b;
                                s2_gain = clamp((_e5394.x / 7f), 0.25f, 2.2f);
                                let _e5403 = ps_b;
                                s2_alpha = clamp((sqrt((2f / max((_e5403.y + 2f), 3f))) * 0.52f), 0.14f, 0.45f);
                                let _e5417 = s2_alpha;
                                let _e5418 = s2_alpha;
                                let _e5420 = geom_spec_var;
                                s2_alpha_aa = sqrt(clamp(((_e5417 * _e5418) + (f32(_e5420) * 0.65f)), 0.0001f, 0.95f));
                                let _e5430 = nh_3;
                                let _e5431 = s2_alpha_aa;
                                let _e5432 = ggx_d(_e5430, _e5431);
                                let _e5436 = s2_gain;
                                lobe_mid = ((f32(_e5432) * 0.15f) * _e5436);
                                let _e5441 = is_inst;
                                if !((kMobileFast && _e5441)) {
                                    {
                                        let _e5444 = ps_b;
                                        s3_gain = clamp((_e5444.z / 6f), 0.25f, 2.2f);
                                        let _e5453 = ps_b;
                                        s3_alpha = clamp((sqrt((2f / max((_e5453.w + 2f), 3f))) * 0.82f), 0.28f, 0.72f);
                                        let _e5467 = s3_alpha;
                                        let _e5468 = s3_alpha;
                                        let _e5470 = geom_spec_var;
                                        s3_alpha_aa = sqrt(clamp(((_e5467 * _e5468) + (f32(_e5470) * 0.5f)), 0.0001f, 0.95f));
                                        let _e5480 = nh_3;
                                        let _e5481 = s3_alpha_aa;
                                        let _e5482 = ggx_d(_e5480, _e5481);
                                        let _e5486 = s3_gain;
                                        lobe_broad = ((f32(_e5482) * 0.24f) * _e5486);
                                    }
                                }
                                let _e5488 = base;
                                flake_tint = mix(_e5488, vec3(0.95f), vec3(0.35f));
                                let _e5495 = basecoat;
                                let _e5496 = base;
                                let _e5497 = met_cube;
                                let _e5500 = paint_drive_atten;
                                let _e5503 = paint_metallic;
                                let _e5505 = base_atten_ibl;
                                basecoat = (_e5495 + ((((_e5496 * _e5497) * (0.36f * _e5500)) * _e5503) * _e5505));
                                let _e5508 = basecoat;
                                let _e5509 = base;
                                let _e5510 = direct_col;
                                let _e5512 = lobe_mid;
                                let _e5513 = lobe_broad;
                                let _e5516 = ndl;
                                let _e5518 = lit_2;
                                let _e5520 = paint_metallic;
                                let _e5522 = base_atten_direct;
                                basecoat = (_e5508 + ((((((_e5509 * _e5510) * (_e5512 + _e5513)) * _e5516) * _e5518) * _e5520) * _e5522));
                                let _e5529 = is_inst;
                                let _e5532 = flake_boost;
                                if ((((kEnableCarDetail && !(kEnvProbe)) && !(kMobileFast)) && !(_e5529)) && (_e5532 > 0.01f)) {
                                    {
                                        let _e5536 = v_local_pos_1;
                                        let _e5537 = n_6;
                                        let _e5538 = h_6;
                                        let _e5539 = T_frame;
                                        let _e5540 = B_frame;
                                        let _e5542 = frame;
                                        let _e5545 = eval_multiscale_flake(_e5536, _e5537, _e5538, _e5539, _e5540, 220f, _e5542.phase_b_params.x);
                                        glint = _e5545;
                                        let _e5547 = basecoat;
                                        let _e5548 = flake_tint;
                                        let _e5549 = direct_col;
                                        let _e5551 = glint;
                                        let _e5553 = flake_boost;
                                        let _e5554 = frame;
                                        let _e5562 = ndl;
                                        let _e5564 = lit_2;
                                        let _e5566 = paint_metallic;
                                        let _e5568 = base_atten_direct;
                                        basecoat = (_e5547 + (((((((_e5548 * _e5549) * _e5551) * (_e5553 * clamp(_e5554.mat_car_scales.y, 0f, 2.5f))) * _e5562) * _e5564) * _e5566) * _e5568));
                                    }
                                }
                            }
                        }
                        let _e5571 = basecoat;
                        let _e5572 = F_coat_v;
                        let _e5573 = coat_refl;
                        let _e5576 = coat_spec;
                        let _e5578 = emissive;
                        colour_2 = (((_e5571 + (_e5572 * _e5573)) + _e5576) + _e5578);
                    }
                } else {
                    let _e5580 = kAllowOpaqueMats;
                    let _e5581 = kIsInstPass;
                    let _e5585 = klass;
                    let _e5588 = submat;
                    let _e5591 = submat;
                    if (((_e5580 && !((kMobileFast && _e5581))) && (_e5585 == kRim)) && ((_e5588 == 3u) || (_e5591 == 13u))) {
                        {
                            let _e5596 = v_hub_radial_1;
                            let _e5597 = n_6;
                            let _e5598 = v_hub_radial_1;
                            let _e5599 = n_6;
                            rad_v = (_e5596 - (_e5597 * dot(_e5598, _e5599)));
                            let _e5604 = rad_v;
                            rlen = length(_e5604);
                            let _e5607 = rlen;
                            if (_e5607 > 0.0001f) {
                                let _e5610 = rad_v;
                                let _e5611 = rlen;
                                local_153 = (_e5610 / vec3(_e5611));
                            } else {
                                let _e5614 = T_frame;
                                local_153 = _e5614;
                            }
                            let _e5616 = local_153;
                            R_axis = _e5616;
                            let _e5618 = n_6;
                            let _e5619 = R_axis;
                            T_axis = normalize(cross(_e5618, _e5619));
                            let _e5626 = geom_spec_var;
                            rotor_at = sqrt(clamp((0.0081f + _e5626), 0.0001f, 0.95f));
                            let _e5636 = geom_spec_var;
                            rotor_ab = sqrt(clamp((0.20249999f + _e5636), 0.0001f, 0.95f));
                            let _e5643 = n_6;
                            let _e5644 = h_6;
                            let _e5645 = T_axis;
                            let _e5646 = R_axis;
                            let _e5647 = rotor_at;
                            let _e5648 = rotor_ab;
                            let _e5649 = aniso_ggx_d(_e5643, _e5644, _e5645, _e5646, _e5647, _e5648);
                            d_aniso = f32(_e5649);
                            let _e5654 = base;
                            let _e5657 = metal;
                            rotor_f0_ = mix(vec3(0.04f), (_e5654 * 1.15f), vec3(_e5657));
                            let _e5662 = nv;
                            omv_rot = (1f - _e5662);
                            let _e5665 = omv_rot;
                            let _e5666 = omv_rot;
                            omv_rot2_ = (_e5665 * _e5666);
                            let _e5669 = rotor_f0_;
                            let _e5672 = rotor_f0_;
                            let _e5674 = omv_rot2_;
                            let _e5675 = omv_rot2_;
                            let _e5677 = omv_rot;
                            rotor_f = (_e5669 + ((vec3(1f) - _e5672) * ((_e5674 * _e5675) * _e5677)));
                            let _e5682 = direct_col;
                            let _e5683 = rotor_f;
                            let _e5685 = d_aniso;
                            let _e5689 = ndl;
                            let _e5691 = lit_2;
                            let _e5693 = dyn_spec_std;
                            aniso_spec = (((((_e5682 * _e5683) * (_e5685 * 0.18f)) * _e5689) * _e5691) + (_e5693 * 0.45f));
                            let _e5701 = kIsInstPass;
                            if !(_e5701) {
                                {
                                    let _e5705 = flags;
                                    if ((_e5705 & kFlagInstanced) == 0u) {
                                        {
                                            let _e5709 = v_local_pos_1;
                                            disc_r = length(_e5709.yz);
                                            let _e5713 = draw;
                                            let _e5718 = draw;
                                            if ((_e5713.params.w >= 0.08f) && (_e5718.params.w <= 0.3f)) {
                                                let _e5724 = draw;
                                                local_154 = _e5724.params.w;
                                            } else {
                                                local_154 = 0.175f;
                                            }
                                            let _e5729 = local_154;
                                            rotor_r = _e5729;
                                            let _e5731 = rotor_r;
                                            let _e5734 = rotor_r;
                                            let _e5737 = disc_r;
                                            let _e5740 = rotor_r;
                                            let _e5743 = rotor_r;
                                            let _e5746 = disc_r;
                                            pad_ring = (smoothstep((_e5731 * 0.42f), (_e5734 * 0.64f), _e5737) * (1f - smoothstep((_e5740 * 0.94f), (_e5743 * 1.18f), _e5746)));
                                            let _e5751 = submat;
                                            let _e5754 = v_position_1;
                                            is_rear_rotor = ((_e5751 == 13u) || (_e5754.z > 0.15f));
                                            let _e5760 = frame;
                                            let _e5763 = frame;
                                            front_h = max(_e5760.dyn_light_meta.y, _e5763.phase_b_params.y);
                                            let _e5768 = frame;
                                            let _e5773 = frame;
                                            if ((_e5768.dyn_light_meta.y > 0.0001f) || (_e5773.dyn_light_meta.z > 0.0001f)) {
                                                let _e5779 = frame;
                                                local_155 = _e5779.dyn_light_meta.z;
                                            } else {
                                                let _e5782 = frame;
                                                local_155 = (_e5782.phase_b_params.y * 0.4286f);
                                            }
                                            let _e5788 = local_155;
                                            rear_h = _e5788;
                                            let _e5790 = is_rear_rotor;
                                            if _e5790 {
                                                let _e5791 = rear_h;
                                                local_156 = _e5791;
                                            } else {
                                                let _e5792 = front_h;
                                                local_156 = _e5792;
                                            }
                                            let _e5794 = local_156;
                                            rotor_heat = _e5794;
                                            let _e5795 = rotor_heat;
                                            let _e5796 = blackbody_rotor_rgb(_e5795);
                                            let _e5797 = pad_ring;
                                            let _e5799 = frame;
                                            thermal_glow = ((_e5796 * _e5797) * clamp(_e5799.track_road_rotor.w, 0f, 2.5f));
                                        }
                                    }
                                }
                            }
                            let _e5806 = r;
                            let _e5808 = gloss;
                            let _e5812 = env(_e5806, ((1f - _e5808) * 6f));
                            let _e5813 = frame;
                            let _e5817 = occ_refl;
                            reflection = ((_e5812 * _e5813.reflect_tint.xyz) * _e5817);
                            let _e5820 = base;
                            let _e5822 = metal;
                            let _e5825 = diffuse_light;
                            let _e5827 = rotor_f;
                            let _e5828 = reflection;
                            let _e5833 = aniso_spec;
                            let _e5835 = thermal_glow;
                            let _e5837 = emissive;
                            colour_2 = ((((((_e5820 * (1f - _e5822)) * _e5825) + ((_e5827 * _e5828) * 0.85f)) + _e5833) + _e5835) + _e5837);
                        }
                    } else {
                        {
                            let _e5840 = nv;
                            omv_std = (1f - _e5840);
                            let _e5843 = omv_std;
                            let _e5844 = omv_std;
                            omv_std2_ = (_e5843 * _e5844);
                            let _e5847 = reflectivity;
                            let _e5848 = gloss;
                            let _e5849 = reflectivity;
                            let _e5851 = reflectivity;
                            let _e5853 = omv_std2_;
                            let _e5854 = omv_std2_;
                            let _e5856 = omv_std;
                            fresnel = (_e5847 + ((max(_e5848, _e5849) - _e5851) * ((_e5853 * _e5854) * _e5856)));
                            let _e5861 = fresnel;
                            let _e5863 = base;
                            let _e5866 = fresnel;
                            let _e5869 = metal;
                            specular_colour = mix(vec3(_e5861), (_e5863 * mix(0.5f, 1f, _e5866)), vec3(_e5869));
                            let _e5875 = gloss;
                            let _e5876 = gloss;
                            env_gain = mix(0.12f, 1f, (_e5875 * _e5876));
                            let _e5880 = klass;
                            if (_e5880 == kInterior) {
                                {
                                    let _e5882 = submat;
                                    if (_e5882 == 23u) {
                                        local_159 = 0f;
                                    } else {
                                        let _e5886 = submat;
                                        if (_e5886 == 19u) {
                                            local_158 = 0.18f;
                                        } else {
                                            let _e5890 = submat;
                                            if (_e5890 == 5u) {
                                                local_157 = 0.1f;
                                            } else {
                                                local_157 = 0.02f;
                                            }
                                            let _e5896 = local_157;
                                            local_158 = _e5896;
                                        }
                                        let _e5898 = local_158;
                                        local_159 = _e5898;
                                    }
                                    let _e5900 = local_159;
                                    env_gain = _e5900;
                                }
                            } else {
                                let _e5901 = klass;
                                let _e5903 = submat;
                                if ((_e5901 == kChrome) && (_e5903 == 24u)) {
                                    {
                                        env_gain = 0.3f;
                                    }
                                } else {
                                    let _e5908 = is_matte_paint;
                                    let _e5909 = kIsInstPass;
                                    let _e5912 = flags;
                                    if ((_e5908 && !(_e5909)) && ((_e5912 & kFlagInstanced) == 0u)) {
                                        {
                                            let _e5917 = frame;
                                            env_gain = clamp((_e5917.paint_shader_a.z * 0.35f), 0.04f, 0.35f);
                                        }
                                    }
                                }
                            }
                            let _e5926 = gloss;
                            let _e5930 = geom_spec_var;
                            std_env_lod = clamp((((1f - _e5926) * 6f) + (f32(_e5930) * 10f)), 0f, 6f);
                            let _e5939 = env_gain;
                            if (_e5939 > 0.01f) {
                                let _e5942 = r;
                                let _e5943 = std_env_lod;
                                let _e5944 = env(_e5942, _e5943);
                                let _e5945 = frame;
                                let _e5949 = occ_refl;
                                let _e5951 = env_gain;
                                local_160 = (((_e5944 * _e5945.reflect_tint.xyz) * _e5949) * _e5951);
                            } else {
                                local_160 = vec3(0f);
                            }
                            let _e5956 = local_160;
                            reflection_1 = _e5956;
                            let _e5960 = gloss;
                            spec_exp = mix(8f, 400f, _e5960);
                            let _e5963 = gloss;
                            spec_gain = _e5963;
                            let _e5965 = klass;
                            if (_e5965 == kInterior) {
                                {
                                    let _e5967 = submat;
                                    if (_e5967 == 23u) {
                                        {
                                            spec_gain = 0f;
                                        }
                                    } else {
                                        let _e5971 = submat;
                                        let _e5974 = submat;
                                        if ((_e5971 == 5u) || (_e5974 == 19u)) {
                                            {
                                                let _e5980 = gloss;
                                                spec_exp = mix(16f, 120f, _e5980);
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
                                let _e5984 = is_matte_paint;
                                let _e5985 = kIsInstPass;
                                let _e5988 = flags;
                                if ((_e5984 && !(_e5985)) && ((_e5988 & kFlagInstanced) == 0u)) {
                                    {
                                        let _e5993 = frame;
                                        spec_exp = clamp(_e5993.paint_shader_b.y, 4f, 64f);
                                        let _e5999 = frame;
                                        spec_gain = clamp((_e5999.paint_shader_b.x * 0.14f), 0.08f, 0.48f);
                                    }
                                }
                            }
                            let _e6007 = spec_exp;
                            let _e6008 = geom_spec_var;
                            let _e6009 = spec_aa_power(_e6007, _e6008);
                            spec_exp_aa = _e6009;
                            let _e6011 = nh_3;
                            let _e6012 = spec_exp_aa;
                            let _e6013 = safe_spec_pow(_e6011, _e6012);
                            spec_pow_v = f32(_e6013);
                            let _e6016 = frame;
                            if (kDriveMode || (_e6016.drive.w > 0.5f)) {
                                let _e6022 = direct_col;
                                let _e6023 = spec_pow_v;
                                let _e6025 = spec_exp_aa;
                                let _e6034 = ndl;
                                let _e6036 = lit_2;
                                let _e6038 = spec_gain;
                                let _e6040 = dyn_spec_std;
                                let _e6041 = klass;
                                if (_e6041 == kInterior) {
                                    let _e6043 = spec_gain;
                                    local_161 = _e6043;
                                } else {
                                    local_161 = 1f;
                                }
                                let _e6046 = local_161;
                                local_162 = ((((((_e6022 * _e6023) * min((f32((_e6025 + 8f)) * 0.04f), 12f)) * _e6034) * _e6036) * _e6038) + (_e6040 * _e6046));
                            } else {
                                let _e6049 = spec_pow_v;
                                let _e6050 = direct_col;
                                let _e6052 = spec_gain;
                                let _e6054 = spec_exp_aa;
                                let _e6057 = spec_exp;
                                local_162 = (((_e6049 * _e6050) * _e6052) * clamp(f32(((_e6054 + 2f) / (_e6057 + 2f))), 0.3f, 1f));
                            }
                            let _e6067 = local_162;
                            highlight = _e6067;
                            let _e6069 = base;
                            let _e6071 = metal;
                            let _e6074 = diffuse_scale;
                            let _e6076 = diffuse_light;
                            let _e6078 = specular_colour;
                            let _e6079 = reflection_1;
                            let _e6080 = highlight;
                            let _e6084 = emissive;
                            colour_2 = (((((_e6069 * (1f - _e6071)) * _e6074) * _e6076) + (_e6078 * (_e6079 + _e6080))) + _e6084);
                            let _e6086 = kAllowOpaqueMats;
                            let _e6087 = kIsInstPass;
                            let _e6091 = klass;
                            if ((_e6086 && !((kMobileFast && _e6087))) && (_e6091 == kTyre)) {
                                {
                                    let _e6094 = nh_3;
                                    let _e6095 = nh_3;
                                    nh2_ = (_e6094 * _e6095);
                                    let _e6098 = nh2_;
                                    let _e6099 = nh2_;
                                    let _e6101 = nh_3;
                                    let _e6105 = ndl;
                                    let _e6107 = lit_2;
                                    rubber_spec = (((((_e6098 * _e6099) * _e6101) * 0.16f) * _e6105) * _e6107);
                                    let _e6110 = omv_std2_;
                                    let _e6111 = omv_std;
                                    rubber_rim = ((_e6110 * _e6111) * 0.06f);
                                    if kMobileFast {
                                        let _e6116 = diffuse_light;
                                        local_163 = _e6116;
                                    } else {
                                        let _e6117 = n_6;
                                        let _e6119 = env(_e6117, 5f);
                                        local_163 = _e6119;
                                    }
                                    let _e6121 = local_163;
                                    tyre_env = _e6121;
                                    let _e6123 = colour_2;
                                    let _e6124 = direct_col;
                                    let _e6125 = rubber_spec;
                                    let _e6127 = tyre_env;
                                    let _e6128 = rubber_rim;
                                    let _e6130 = occlusion;
                                    colour_2 = (_e6123 + ((_e6124 * _e6125) + ((_e6127 * _e6128) * _e6130)));
                                }
                            }
                        }
                    }
                }
            }
            let _e6134 = frame;
            let _e6142 = flags;
            if ((kDriveMode || (_e6134.drive.w > 0.5f)) && ((kCarPassMode != 0i) || ((_e6142 & kFlagMirror) == 0u))) {
                {
                    let _e6148 = colour_2;
                    let _e6149 = eye_dist;
                    let _e6150 = view;
                    let _e6152 = up_3;
                    let _e6153 = key;
                    let _e6156 = apply_car_haze_dir(_e6148, _e6149, -(_e6150), _e6152, _e6153, 1f, false);
                    colour_2 = _e6156;
                }
            }
            let _e6157 = colour_2;
            let _e6158 = frame;
            colour_2 = (_e6157 * _e6158.options.x);
            let _e6162 = alpha_2;
            out_a = _e6162;
            let _e6167 = kAllowOpaqueMats;
            let _e6169 = klass;
            let _e6172 = flags;
            let _e6179 = flags;
            if (((((kLinearOut && kEnableSsr) && _e6167) && (_e6169 != kGlass)) && ((_e6172 & kFlagCutout) == 0u)) && ((kCarPassMode != 0i) || ((_e6179 & kFlagMirror) == 0u))) {
                {
                    let _e6185 = is_clearcoat;
                    if _e6185 {
                        {
                            let _e6186 = is_factory_matte;
                            if _e6186 {
                                local_164 = 0f;
                            } else {
                                let _e6189 = coat_mask;
                                local_164 = clamp((0.52f * _e6189), 0f, 0.58f);
                            }
                            let _e6195 = local_164;
                            out_a = _e6195;
                        }
                    } else {
                        let _e6196 = klass;
                        let _e6198 = submat;
                        if ((_e6196 == kChrome) && (_e6198 != 24u)) {
                            {
                                out_a = 0.95f;
                            }
                        } else {
                            let _e6203 = klass;
                            let _e6205 = submat;
                            if ((_e6203 == kOpaque) && (_e6205 == 26u)) {
                                {
                                    out_a = 0.7f;
                                }
                            } else {
                                let _e6210 = klass;
                                if (_e6210 == kRim) {
                                    {
                                        let _e6212 = submat;
                                        if (_e6212 == 1u) {
                                            local_166 = 0.85f;
                                        } else {
                                            let _e6216 = submat;
                                            let _e6219 = submat;
                                            if ((_e6216 == 2u) || (_e6219 == 14u)) {
                                                local_165 = 0f;
                                            } else {
                                                local_165 = 0.45f;
                                            }
                                            let _e6226 = local_165;
                                            local_166 = _e6226;
                                        }
                                        let _e6228 = local_166;
                                        out_a = _e6228;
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
            let _e6230 = colour_2;
            let _e6231 = out_rgb(_e6230);
            encoded_rgb = _e6231;
            let _e6233 = post_premul;
            if _e6233 {
                let _e6234 = encoded_rgb;
                let _e6235 = out_a;
                encoded_rgb = (_e6234 * _e6235);
            }
            let _e6237 = encoded_rgb;
            let _e6238 = out_a;
            out_color = vec4<f32>(_e6237.x, _e6237.y, _e6237.z, _e6238);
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
