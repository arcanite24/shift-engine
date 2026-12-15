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

struct Draw {
    model: mat4x4<f32>,
    sun: vec4<f32>,
    up: vec4<f32>,
    tint: vec4<f32>,
    params: vec4<f32>,
}

struct HexTileSample {
    uv1_: vec2<f32>,
    uv2_: vec2<f32>,
    uv3_: vec2<f32>,
    cs1_: vec2<f32>,
    cs2_: vec2<f32>,
    cs3_: vec2<f32>,
}

struct FragmentOutput {
    @location(0) out_color: vec4<f32>,
}

const kOpaque: u32 = 0u;
const kCoverage: u32 = 1u;
const kAlpha: u32 = 2u;
const kAdditive: u32 = 3u;
const kFlagTextured: u32 = 1u;
const kFlagSky: u32 = 2u;
const kFlagVertexBlend: u32 = 4u;
const kFlagSplat: u32 = 8u;
const kFlagVertexFade: u32 = 16u;
const kFlagBillboard: u32 = 32u;
const kFlagAlphaTest: u32 = 64u;
const kFlagLodNear: u32 = 128u;
const kFlagLodFar: u32 = 256u;
const kFlagLodOne: u32 = 512u;
const kFlagUnlitVertexColor: u32 = 1024u;
const kFlagLightMap: u32 = 2048u;
const kFlagNormalMap: u32 = 4096u;
const kFlagAoMap: u32 = 8192u;
const kFlagLayerC: u32 = 16384u;
const kFlagWater: u32 = 32768u;
const kFlagVertexLit: u32 = 65536u;
const kFlagAnimFlag: u32 = 131072u;
const kFlagGrass: u32 = 262144u;
const kFlagSpecMap: u32 = 524288u;
const kFlagRoad: u32 = 1048576u;
const kFlagDecalNoise: u32 = 2097152u;
const kFlagWaterNormalB: u32 = 4194304u;
const kFlagEmissiveMap: u32 = 8388608u;
const kFlagRoadNoise: u32 = 2097152u;
const kFlagRoadModulate: u32 = 4194304u;
const kSkyHorizon: vec3<f32> = vec3<f32>(0.42f, 0.56f, 0.72f);
const kSkyZenith: vec3<f32> = vec3<f32>(0.05f, 0.16f, 0.5f);
const kFogNear: f32 = 200f;
const kFogFar: f32 = 4000f;
const kFogMax: f32 = 0.9f;
const kSunColour: vec3<f32> = vec3<f32>(0.9695f, 0.8358f, 0.584f);
const kSkyColour: vec3<f32> = vec3<f32>(0.1687f, 0.2229f, 0.2746f);
const kGroundColour: vec3<f32> = vec3<f32>(0.1788f, 0.1729f, 0.1024f);
const kPostGrade: vec3<f32> = vec3<f32>(1.1f, 0.88f, 0.88f);

@id(0) override kLinearOut: bool = false;
@id(2) override kMobileFast: bool = false;
@id(3) override kEnablePcss: bool = true;
@id(4) override kEnableHexTiling: bool = true;
@id(6) override kEnvProbe: bool = false;
@id(7) override kWorldPassMode: i32 = 3i;
@id(12) override kWorldDayOnly: bool = false;
@id(8) override kThreeCascades: bool = true;
@id(9) override kEnableSsr: bool = true;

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
@group(0) @binding(11) 
var shadow_depth_raw_tex: texture_2d_array<f32>;
@group(0) @binding(27) 
var shadow_depth_raw_smp: sampler;
@group(0) @binding(4) 
var<uniform> headlights: Headlights;
@group(1) @binding(0) 
var albedo_tex: texture_2d<f32>;
@group(1) @binding(16) 
var albedo_smp: sampler;
@group(1) @binding(1) 
var layer_b_tex: texture_2d<f32>;
@group(1) @binding(17) 
var layer_b_smp: sampler;
@group(1) @binding(2) 
var splat_map_tex: texture_2d<f32>;
@group(1) @binding(18) 
var splat_map_smp: sampler;
@group(1) @binding(3) 
var light_map_tex: texture_2d<f32>;
@group(1) @binding(19) 
var light_map_smp: sampler;
@group(1) @binding(4) 
var normal_map_tex: texture_2d<f32>;
@group(1) @binding(20) 
var normal_map_smp: sampler;
@group(1) @binding(5) 
var ao_map_tex: texture_2d<f32>;
@group(1) @binding(21) 
var ao_map_smp: sampler;
@group(1) @binding(6) 
var layer_c_tex: texture_2d<f32>;
@group(1) @binding(22) 
var layer_c_smp: sampler;
@group(1) @binding(7) 
var spec_map_tex: texture_2d<f32>;
@group(1) @binding(23) 
var spec_map_smp: sampler;
@group(2) @binding(0) 
var<uniform> draw: Draw;
var<private> v_position_1: vec3<f32>;
var<private> v_normal_1: vec3<f32>;
var<private> v_uv0_1: vec2<f32>;
var<private> v_uv1_1: vec2<f32>;
var<private> v_colour_1: vec4<f32>;
var<private> v_fade_1: vec2<f32>;
var<private> v_uv2_1: vec2<f32>;
var<private> v_emissive_thresh_1: f32;
var<private> out_color: vec4<f32>;
var<private> gl_FragCoord_1: vec4<f32>;

fn sample_light_map_clamp(uv: vec2<f32>) -> vec4<f32> {
    var uv_1: vec2<f32>;

    uv_1 = uv;
    let _e152 = uv_1;
    let _e153 = textureSample(light_map_tex, light_map_smp, _e152);
    return _e153;
}

fn dither_threshold() -> f32 {
    var k: vec2<f32> = vec2<f32>(0.06711056f, 0.00583715f);

    let _e206 = gl_FragCoord_1;
    let _e208 = k;
    return fract((52.982918f * fract(dot(_e206.xy, _e208))));
}

fn sky_hash(p: vec2<f32>) -> f32 {
    var p_1: vec2<f32>;
    var q: vec3<f32>;

    p_1 = p;
    let _e211 = p_1;
    q = fract((vec3<f32>(_e211.xyx) * 0.1031f));
    let _e218 = q;
    let _e219 = q;
    let _e220 = q;
    q = (_e218 + vec3(dot(_e219, (_e220.yzx + vec3(33.33f)))));
    let _e228 = q;
    let _e230 = q;
    let _e233 = q;
    return fract(((_e228.x + _e230.y) * _e233.z));
}

fn sky_noise(p_2: vec2<f32>) -> f32 {
    var p_3: vec2<f32>;
    var i: vec2<f32>;
    var f: vec2<f32>;

    p_3 = p_2;
    let _e211 = p_3;
    i = floor(_e211);
    let _e214 = p_3;
    f = fract(_e214);
    let _e217 = f;
    let _e218 = f;
    let _e222 = f;
    f = ((_e217 * _e218) * (vec2(3f) - (2f * _e222)));
    let _e227 = i;
    let _e228 = sky_hash(_e227);
    let _e229 = i;
    let _e236 = sky_hash((_e229 + vec2<f32>(1f, 0f)));
    let _e237 = f;
    let _e240 = i;
    let _e247 = sky_hash((_e240 + vec2<f32>(0f, 1f)));
    let _e248 = i;
    let _e255 = sky_hash((_e248 + vec2<f32>(1f, 1f)));
    let _e256 = f;
    let _e259 = f;
    return mix(mix(_e228, _e236, _e237.x), mix(_e247, _e255, _e256.x), _e259.y);
}

fn sky_fbm(p_4: vec2<f32>) -> f32 {
    var p_5: vec2<f32>;
    var v: f32 = 0f;
    var a: f32 = 0.5f;
    var i_1: i32 = 0i;

    p_5 = p_4;
    loop {
        let _e217 = i_1;
        if !((_e217 < 5i)) {
            break;
        }
        {
            let _e224 = v;
            let _e225 = a;
            let _e226 = p_5;
            let _e227 = sky_noise(_e226);
            v = (_e224 + (_e225 * _e227));
            let _e230 = p_5;
            p_5 = ((_e230 * 2.03f) + vec2<f32>(17.1f, 9.2f));
            let _e237 = a;
            a = (_e237 * 0.5f);
        }
        continuing {
            let _e221 = i_1;
            i_1 = (_e221 + 1i);
        }
    }
    let _e240 = v;
    return _e240;
}

fn sky_colour(dir: vec3<f32>, up: vec3<f32>, sun: vec3<f32>) -> vec3<f32> {
    var dir_1: vec3<f32>;
    var up_1: vec3<f32>;
    var sun_1: vec3<f32>;
    var h: f32;
    var hc: f32;
    var toward: f32;
    var sun_elev: f32;
    var day_vis: f32;
    var night_amt: f32;
    var tod_horizon: vec3<f32>;
    var tod_zenith: vec3<f32>;
    var sky: vec3<f32>;
    var local: vec3<f32>;
    var side: vec3<f32>;
    var fwd: vec3<f32>;
    var uv_2: vec2<f32>;
    var c: f32;
    var cover: f32;
    var cloud_lit: vec3<f32>;
    var cloud: vec3<f32>;
    var local_1: f32;
    var sky_1: vec3<f32>;
    var local_2: vec3<f32>;
    var side_1: vec3<f32>;
    var fwd_1: vec3<f32>;
    var uv_3: vec2<f32>;
    var c_1: f32;
    var cover_1: f32;
    var cloud_1: vec3<f32>;
    var local_3: f32;

    dir_1 = dir;
    up_1 = up;
    sun_1 = sun;
    let _e215 = dir_1;
    let _e216 = up_1;
    h = dot(_e215, _e216);
    let _e219 = h;
    hc = clamp(_e219, 0f, 1f);
    let _e224 = dir_1;
    let _e225 = sun_1;
    toward = max(dot(_e224, _e225), 0f);
    let _e230 = frame;
    if (_e230.sun_color.w >= 0f) {
        {
            let _e235 = sun_1;
            let _e236 = up_1;
            sun_elev = dot(_e235, _e236);
            let _e242 = sun_elev;
            day_vis = smoothstep(-0.08f, 0.16f, _e242);
            let _e245 = frame;
            night_amt = clamp(_e245.sky_color.w, 0f, 1f);
            let _e252 = frame;
            let _e257 = frame;
            let _e262 = night_amt;
            tod_horizon = mix((_e252.fog_color.xyz * 1.45f), (_e257.sky_color.xyz * 0.72f), vec3((_e262 * 0.55f)));
            let _e268 = frame;
            let _e273 = night_amt;
            tod_zenith = (_e268.sky_color.xyz * mix(1.25f, 0.45f, _e273));
            let _e277 = tod_horizon;
            let _e278 = tod_zenith;
            let _e279 = hc;
            sky = mix(_e277, _e278, vec3(pow(_e279, 0.55f)));
            let _e285 = sky;
            let _e286 = frame;
            let _e289 = toward;
            let _e293 = hc;
            let _e298 = day_vis;
            sky = mix(_e285, _e286.fog_scatter.xyz, vec3((((pow(_e289, 6f) * (1f - _e293)) * 0.55f) * _e298)));
            let _e302 = sky;
            let _e303 = frame;
            let _e306 = toward;
            let _e311 = toward;
            let _e318 = day_vis;
            sky = (_e302 + ((_e303.sun_color.xyz * ((pow(_e306, 64f) * 0.55f) + (pow(_e311, 900f) * 5f))) * _e318));
            let _e321 = h;
            if (_e321 > 0.02f) {
                {
                    let _e324 = up_1;
                    if (abs(_e324.y) < 0.9f) {
                        let _e329 = up_1;
                        local = cross(_e329, vec3<f32>(0f, 1f, 0f));
                    } else {
                        let _e338 = up_1;
                        local = cross(_e338, vec3<f32>(1f, 0f, 0f));
                    }
                    let _e348 = local;
                    side = normalize(_e348);
                    let _e351 = side;
                    let _e352 = up_1;
                    fwd = cross(_e351, _e352);
                    let _e355 = dir_1;
                    let _e356 = side;
                    let _e358 = dir_1;
                    let _e359 = fwd;
                    let _e362 = h;
                    uv_2 = (vec2<f32>(dot(_e355, _e356), dot(_e358, _e359)) / vec2((_e362 + 0.08f)));
                    let _e368 = uv_2;
                    uv_2 = clamp(_e368, vec2(-40f), vec2(40f));
                    let _e375 = uv_2;
                    let _e378 = sky_fbm((_e375 * 1.6f));
                    c = _e378;
                    let _e382 = c;
                    let _e386 = h;
                    cover = (smoothstep(0.48f, 0.78f, _e382) * smoothstep(0.02f, 0.22f, _e386));
                    let _e390 = frame;
                    let _e395 = night_amt;
                    let _e398 = frame;
                    let _e402 = sun_elev;
                    let _e406 = day_vis;
                    cloud_lit = ((_e390.sky_color.xyz * mix(1.4f, 0.55f, _e395)) + (_e398.sun_color.xyz * ((0.65f * max(_e402, 0f)) * _e406)));
                    let _e411 = cloud_lit;
                    let _e414 = cloud_lit;
                    let _e419 = c;
                    cloud = mix((_e411 * 0.65f), (_e414 * 1.15f), vec3(smoothstep(0.5f, 0.9f, _e419)));
                    let _e424 = cloud;
                    let _e425 = frame;
                    let _e428 = toward;
                    let _e434 = day_vis;
                    cloud = (_e424 + (((_e425.sun_color.xyz * pow(_e428, 8f)) * 0.3f) * _e434));
                    let _e437 = sky;
                    let _e438 = cloud;
                    let _e439 = cover;
                    let _e442 = night_amt;
                    sky = mix(_e437, _e438, vec3((_e439 * mix(0.82f, 0.3f, _e442))));
                }
            }
            let _e447 = sky;
            let _e451 = h;
            if (_e451 < 0f) {
                local_1 = 0.65f;
            } else {
                local_1 = 1f;
            }
            let _e457 = local_1;
            return (max(_e447, vec3(0f)) * _e457);
        }
    }
    let _e459 = hc;
    sky_1 = mix(kSkyHorizon, kSkyZenith, vec3(pow(_e459, 0.55f)));
    let _e465 = sky_1;
    let _e470 = toward;
    let _e474 = hc;
    sky_1 = mix(_e465, vec3<f32>(0.8f, 0.7f, 0.55f), vec3(((pow(_e470, 6f) * (1f - _e474)) * 0.55f)));
    let _e481 = sky_1;
    let _e482 = toward;
    let _e487 = toward;
    sky_1 = (_e481 + (kSunColour * ((pow(_e482, 64f) * 0.6f) + (pow(_e487, 900f) * 6f))));
    let _e495 = h;
    if (_e495 > 0.02f) {
        {
            let _e498 = up_1;
            if (abs(_e498.y) < 0.9f) {
                let _e503 = up_1;
                local_2 = cross(_e503, vec3<f32>(0f, 1f, 0f));
            } else {
                let _e512 = up_1;
                local_2 = cross(_e512, vec3<f32>(1f, 0f, 0f));
            }
            let _e522 = local_2;
            side_1 = normalize(_e522);
            let _e525 = side_1;
            let _e526 = up_1;
            fwd_1 = cross(_e525, _e526);
            let _e529 = dir_1;
            let _e530 = side_1;
            let _e532 = dir_1;
            let _e533 = fwd_1;
            let _e536 = h;
            uv_3 = (vec2<f32>(dot(_e529, _e530), dot(_e532, _e533)) / vec2((_e536 + 0.08f)));
            let _e542 = uv_3;
            uv_3 = clamp(_e542, vec2(-40f), vec2(40f));
            let _e549 = uv_3;
            let _e552 = sky_fbm((_e549 * 1.6f));
            c_1 = _e552;
            let _e556 = c_1;
            let _e560 = h;
            cover_1 = (smoothstep(0.48f, 0.78f, _e556) * smoothstep(0.02f, 0.22f, _e560));
            let _e574 = c_1;
            cloud_1 = mix(vec3<f32>(0.62f, 0.65f, 0.7f), vec3<f32>(1.05f, 1f, 0.94f), vec3(smoothstep(0.5f, 0.9f, _e574)));
            let _e579 = cloud_1;
            let _e580 = toward;
            cloud_1 = (_e579 + ((kSunColour * pow(_e580, 8f)) * 0.35f));
            let _e587 = sky_1;
            let _e588 = cloud_1;
            let _e589 = cover_1;
            sky_1 = mix(_e587, _e588, vec3((_e589 * 0.85f)));
        }
    }
    let _e594 = sky_1;
    let _e595 = h;
    if (_e595 < 0f) {
        local_3 = 0.85f;
    } else {
        local_3 = 1f;
    }
    let _e601 = local_3;
    return (_e594 * _e601);
}

fn spec_aa_power(p_6: f32, normal_var: f32) -> f32 {
    var p_7: f32;
    var normal_var_1: f32;
    var r2_: f32;
    var r2_aa: f32;

    p_7 = p_6;
    normal_var_1 = normal_var;
    let _e223 = p_7;
    r2_ = (2f / max((_e223 + 2f), 2.001f));
    let _e230 = r2_;
    let _e231 = normal_var_1;
    r2_aa = clamp((_e230 + _e231), 0.0001f, 0.99f);
    let _e238 = r2_aa;
    return max(((2f / _e238) - 2f), 2f);
}

fn sky_grade(c_2: vec3<f32>) -> vec3<f32> {
    var c_3: vec3<f32>;
    var local_4: vec3<f32>;

    c_3 = c_2;
    if kLinearOut {
        let _e221 = c_3;
        local_4 = (_e221 / kPostGrade);
    } else {
        let _e223 = c_3;
        local_4 = _e223;
    }
    let _e225 = local_4;
    return _e225;
}

fn haze_colour(dir_2: vec3<f32>, up_2: vec3<f32>, sun_2: vec3<f32>) -> vec3<f32> {
    var dir_3: vec3<f32>;
    var up_3: vec3<f32>;
    var sun_3: vec3<f32>;
    var hc_1: f32;
    var c_4: vec3<f32>;
    var toward_1: f32;

    dir_3 = dir_2;
    up_3 = up_2;
    sun_3 = sun_2;
    let _e225 = dir_3;
    let _e226 = up_3;
    hc_1 = clamp(dot(_e225, _e226), 0f, 1f);
    let _e232 = hc_1;
    c_4 = mix(kSkyHorizon, kSkyZenith, vec3(pow(_e232, 0.55f)));
    let _e238 = dir_3;
    let _e239 = sun_3;
    toward_1 = max(dot(_e238, _e239), 0f);
    let _e244 = c_4;
    let _e249 = toward_1;
    let _e253 = hc_1;
    let _e260 = sky_grade(mix(_e244, vec3<f32>(0.8f, 0.7f, 0.55f), vec3(((pow(_e249, 6f) * (1f - _e253)) * 0.55f))));
    return _e260;
}

fn haze_transmittance(position: vec3<f32>, up_4: vec3<f32>) -> f32 {
    var position_1: vec3<f32>;
    var up_5: vec3<f32>;
    var to: vec3<f32>;
    var d: f32;
    var fog_start: f32;
    var fog_dens: f32;
    var t_dist: f32;
    var fog_dist: f32;
    var world_y: f32;
    var h_span: f32;
    var h_u: f32;
    var h_smooth: f32;
    var fog_amt: f32;
    var f_1: f32;

    position_1 = position;
    up_5 = up_4;
    let _e223 = position_1;
    let _e224 = frame;
    to = (_e223 - _e224.eye.xyz);
    let _e229 = to;
    d = length(_e229);
    let _e232 = frame;
    if (_e232.sun_color.w >= 0f) {
        {
            let _e237 = frame;
            fog_start = _e237.fog_color.w;
            let _e241 = frame;
            fog_dens = max(_e241.fog_params.x, 0f);
            let _e247 = d;
            let _e248 = fog_start;
            let _e253 = fog_dens;
            t_dist = exp2((-(max((_e247 - _e248), 0f)) * _e253));
            let _e258 = t_dist;
            fog_dist = (1f - _e258);
            let _e261 = to;
            let _e262 = up_5;
            let _e265 = frame;
            world_y = (dot(_e261, vec3<f32>(_e262)) + _e265.car_light_bot.w);
            let _e270 = frame;
            let _e273 = frame;
            h_span = max((_e270.fog_params.z - _e273.fog_params.y), 1f);
            let _e280 = world_y;
            let _e281 = frame;
            let _e285 = h_span;
            h_u = clamp(((_e280 - _e281.fog_params.y) / _e285), 0f, 1f);
            let _e291 = h_u;
            let _e292 = h_u;
            let _e296 = h_u;
            h_smooth = ((_e291 * _e292) * (3f - (2f * _e296)));
            let _e301 = fog_dist;
            let _e303 = h_smooth;
            let _e304 = frame;
            fog_amt = clamp((_e301 * (1f - (_e303 * _e304.fog_params.w))), 0f, 1f);
            let _e315 = fog_amt;
            return (1f - _e315);
        }
    }
    let _e318 = d;
    f_1 = (kFogMax * (1f - exp((-(max((_e318 - kFogNear), 0f)) / 1786f))));
    let _e334 = f_1;
    return (1f - _e334);
}

fn apply_haze_dir(colour: vec3<f32>, d_1: f32, view_dir: vec3<f32>, up_6: vec3<f32>, sun_4: vec3<f32>) -> vec3<f32> {
    var colour_1: vec3<f32>;
    var d_2: f32;
    var view_dir_1: vec3<f32>;
    var up_7: vec3<f32>;
    var sun_5: vec3<f32>;
    var fog_start_1: f32;
    var fog_dens_1: f32;
    var t_dist_1: f32;
    var fog_dist_1: f32;
    var world_y_1: f32;
    var h_span_1: f32;
    var h_u_1: f32;
    var h_smooth_1: f32;
    var day_haze: f32;
    var min_aerial: f32;
    var fog_amt_1: f32;
    var sc_dist: f32;
    var fog_col: vec3<f32>;
    var sun_d: f32;
    var sc_ang: f32;
    var f_2: f32;

    colour_1 = colour;
    d_2 = d_1;
    view_dir_1 = view_dir;
    up_7 = up_6;
    sun_5 = sun_4;
    let _e229 = frame;
    if (_e229.sun_color.w >= 0f) {
        {
            let _e234 = frame;
            fog_start_1 = _e234.fog_color.w;
            let _e238 = frame;
            fog_dens_1 = max(_e238.fog_params.x, 0f);
            let _e244 = d_2;
            let _e245 = fog_start_1;
            let _e250 = fog_dens_1;
            t_dist_1 = exp2((-(max((_e244 - _e245), 0f)) * _e250));
            let _e255 = t_dist_1;
            fog_dist_1 = (1f - _e255);
            let _e258 = d_2;
            let _e259 = view_dir_1;
            let _e260 = up_7;
            let _e263 = frame;
            world_y_1 = ((_e258 * dot(_e259, _e260)) + _e263.car_light_bot.w);
            let _e268 = frame;
            let _e271 = frame;
            h_span_1 = max((_e268.fog_params.z - _e271.fog_params.y), 1f);
            let _e278 = world_y_1;
            let _e279 = frame;
            let _e283 = h_span_1;
            h_u_1 = clamp(((_e278 - _e279.fog_params.y) / _e283), 0f, 1f);
            let _e289 = h_u_1;
            let _e290 = h_u_1;
            let _e294 = h_u_1;
            h_smooth_1 = ((_e289 * _e290) * (3f - (2f * _e294)));
            let _e302 = up_7;
            let _e303 = sun_5;
            let _e307 = frame;
            day_haze = (smoothstep(-0.02f, 0.16f, dot(_e302, _e303)) * (1f - clamp(_e307.sky_color.w, 0f, 1f)));
            let _e316 = fog_dist_1;
            let _e319 = day_haze;
            min_aerial = clamp(((_e316 * 0.3f) * _e319), 0f, 0.42f);
            let _e325 = fog_dist_1;
            let _e327 = h_smooth_1;
            let _e328 = frame;
            let _e334 = min_aerial;
            fog_amt_1 = clamp(max((_e325 * (1f - (_e327 * _e328.fog_params.w))), _e334), 0f, 1f);
            let _e340 = d_2;
            sc_dist = clamp((_e340 / 10000f), 0f, 1f);
            let _e347 = frame;
            fog_col = _e347.fog_color.xyz;
            let _e352 = fog_amt_1;
            let _e355 = sc_dist;
            if (!(kMobileFast) || ((_e352 > 0.02f) && (_e355 > 0.02f))) {
                {
                    let _e360 = view_dir_1;
                    let _e361 = sun_5;
                    sun_d = clamp(dot(_e360, _e361), 0f, 1f);
                    let _e368 = sun_d;
                    if (!(kMobileFast) || (_e368 > 0.05f)) {
                        {
                            let _e372 = sun_d;
                            let _e373 = frame;
                            sc_ang = pow(_e372, max(_e373.fog_scatter.w, 1f));
                            let _e380 = fog_col;
                            let _e381 = frame;
                            let _e384 = sc_dist;
                            let _e385 = sc_ang;
                            fog_col = mix(_e380, _e381.fog_scatter.xyz, vec3((_e384 * _e385)));
                        }
                    }
                }
            }
            let _e389 = colour_1;
            let _e391 = fog_amt_1;
            let _e394 = fog_amt_1;
            let _e395 = fog_col;
            return ((_e389 * (1f - _e391)) + (_e394 * _e395));
        }
    }
    let _e399 = d_2;
    f_2 = (kFogMax * (1f - exp((-(max((_e399 - kFogNear), 0f)) / 1786f))));
    let _e414 = colour_1;
    let _e415 = view_dir_1;
    let _e416 = up_7;
    let _e417 = sun_5;
    let _e418 = haze_colour(_e415, _e416, _e417);
    let _e419 = f_2;
    return mix(_e414, _e418, vec3(_e419));
}

fn apply_haze(colour_2: vec3<f32>, position_2: vec3<f32>, up_8: vec3<f32>, sun_6: vec3<f32>) -> vec3<f32> {
    var colour_3: vec3<f32>;
    var position_3: vec3<f32>;
    var up_9: vec3<f32>;
    var sun_7: vec3<f32>;
    var to_1: vec3<f32>;
    var d_3: f32;
    var view_dir_2: vec3<f32>;

    colour_3 = colour_2;
    position_3 = position_2;
    up_9 = up_8;
    sun_7 = sun_6;
    let _e227 = position_3;
    let _e228 = frame;
    to_1 = (_e227 - _e228.eye.xyz);
    let _e233 = to_1;
    d_3 = length(_e233);
    let _e236 = to_1;
    let _e237 = d_3;
    view_dir_2 = vec3<f32>((_e236 / vec3(max(_e237, 0.001f))));
    let _e244 = colour_3;
    let _e245 = d_3;
    let _e246 = view_dir_2;
    let _e247 = up_9;
    let _e248 = sun_7;
    let _e249 = apply_haze_dir(_e244, _e245, _e246, _e247, _e248);
    return _e249;
}

fn encode_srgb(c_5: vec3<f32>) -> vec3<f32> {
    var c_6: vec3<f32>;

    c_6 = c_5;
    let _e221 = c_6;
    c_6 = max(_e221, vec3(0f));
    let _e225 = c_6;
    let _e229 = c_6;
    let _e241 = c_6;
    return mix((_e225 * 12.92f), ((1.055f * pow(_e229, vec3(0.41666666f))) - vec3(0.055f)), step(vec3(0.0031308f), _e241));
}

fn sanitize_hdr(c_7: vec3<f32>, hi: f32) -> vec3<f32> {
    var c_8: vec3<f32>;
    var hi_1: f32;

    c_8 = c_7;
    hi_1 = hi;
    let _e225 = c_8;
    let _e226 = c_8;
    c_8 = select(vec3(0f), _e225, (_e226 >= vec3(0f)));
    let _e233 = c_8;
    let _e234 = hi_1;
    let _e237 = c_8;
    return select(vec3(0f), min(_e233, vec3(_e234)), (_e237 < vec3(32768f)));
}

fn safe_half_vec(a_1: vec3<f32>, b: vec3<f32>) -> vec3<f32> {
    var a_2: vec3<f32>;
    var b_1: vec3<f32>;
    var s: vec3<f32>;
    var l2_: f32;
    var local_5: vec3<f32>;

    a_2 = a_1;
    b_1 = b;
    let _e223 = a_2;
    let _e224 = b_1;
    s = (_e223 + _e224);
    let _e227 = s;
    let _e228 = s;
    l2_ = dot(_e227, _e228);
    let _e231 = l2_;
    if (_e231 > 0.00001f) {
        let _e234 = s;
        let _e235 = l2_;
        local_5 = (_e234 * inverseSqrt(_e235));
    } else {
        local_5 = vec3(0f);
    }
    let _e241 = local_5;
    return _e241;
}

fn safe_spec_pow(x: f32, e: f32) -> f32 {
    var x_1: f32;
    var e_1: f32;
    var xc: f32;
    var local_6: f32;

    x_1 = x;
    e_1 = e;
    let _e223 = x_1;
    xc = clamp(_e223, 0f, 1f);
    let _e228 = xc;
    if (_e228 > 0.0001f) {
        let _e231 = xc;
        let _e232 = e_1;
        local_6 = pow(_e231, _e232);
    } else {
        local_6 = 0f;
    }
    let _e236 = local_6;
    return _e236;
}

fn safe_spec_pow_hp(x_2: f32, e_2: f32) -> f32 {
    var x_3: f32;
    var e_3: f32;
    var xc_1: f32;
    var local_7: f32;

    x_3 = x_2;
    e_3 = e_2;
    let _e223 = x_3;
    xc_1 = clamp(_e223, 0f, 1f);
    let _e228 = xc_1;
    if (_e228 > 0.0001f) {
        let _e231 = xc_1;
        let _e232 = e_3;
        local_7 = pow(_e231, _e232);
    } else {
        local_7 = 0f;
    }
    let _e236 = local_7;
    return _e236;
}

fn out_rgb(c_9: vec3<f32>) -> vec3<f32> {
    var c_10: vec3<f32>;
    var local_8: vec3<f32>;

    c_10 = c_9;
    if kLinearOut {
        let _e221 = c_10;
        let _e223 = sanitize_hdr(_e221, 64f);
        local_8 = _e223;
    } else {
        let _e224 = c_10;
        let _e226 = sanitize_hdr(_e224, 64f);
        let _e227 = encode_srgb(_e226);
        local_8 = _e227;
    }
    let _e229 = local_8;
    return _e229;
}

fn sample_cascade_pcf(s_1: vec4<f32>, layer: f32, is_far: bool) -> f32 {
    var s_2: vec4<f32>;
    var layer_1: f32;
    var is_far_1: bool;
    var uv_4: vec2<f32>;
    var local_9: f32;
    var local_10: f32;
    var pcf_r: f32;
    var t: f32;
    var uv0_: vec2<f32>;
    var uv1_: vec2<f32>;
    var uv2_: vec2<f32>;
    var uv3_: vec2<f32>;
    var acc: f32;
    var uvc: vec2<f32>;

    s_2 = s_1;
    layer_1 = layer;
    is_far_1 = is_far;
    let _e225 = s_2;
    uv_4 = ((_e225.xy * 0.5f) + vec2(0.5f));
    let _e233 = is_far_1;
    let _e237 = frame;
    if ((!(_e233) || !(kMobileFast)) && (_e237.shadow.w > 1.5f)) {
        {
            if kMobileFast {
                local_10 = 0.95f;
            } else {
                let _e244 = is_far_1;
                if _e244 {
                    local_9 = 1.25f;
                } else {
                    local_9 = 1.65f;
                }
                let _e248 = local_9;
                local_10 = _e248;
            }
            let _e250 = local_10;
            pcf_r = _e250;
            let _e252 = frame;
            let _e255 = pcf_r;
            t = (_e252.shadow.y * _e255);
            let _e258 = uv_4;
            let _e259 = t;
            let _e263 = t;
            uv0_ = clamp((_e258 + vec2<f32>(-(_e259), (-0.5f * _e263))), vec2(0.0005f), vec2(0.9995f));
            let _e273 = uv_4;
            let _e275 = t;
            let _e277 = t;
            uv1_ = clamp((_e273 + vec2<f32>((0.5f * _e275), -(_e277))), vec2(0.0005f), vec2(0.9995f));
            let _e287 = uv_4;
            let _e288 = t;
            let _e290 = t;
            uv2_ = clamp((_e287 + vec2<f32>(_e288, (0.5f * _e290))), vec2(0.0005f), vec2(0.9995f));
            let _e300 = uv_4;
            let _e303 = t;
            let _e305 = t;
            uv3_ = clamp((_e300 + vec2<f32>((-0.5f * _e303), _e305)), vec2(0.0005f), vec2(0.9995f));
            let _e314 = uv0_;
            let _e315 = layer_1;
            let _e316 = s_2;
            let _e320 = vec4<f32>(_e314.x, _e314.y, _e315, _e316.z);
            let _e325 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e320.xy, i32(_e320.z), _e320.w);
            acc = _e325;
            let _e327 = acc;
            let _e328 = uv1_;
            let _e329 = layer_1;
            let _e330 = s_2;
            let _e334 = vec4<f32>(_e328.x, _e328.y, _e329, _e330.z);
            let _e339 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e334.xy, i32(_e334.z), _e334.w);
            acc = (_e327 + _e339);
            let _e341 = acc;
            let _e342 = uv2_;
            let _e343 = layer_1;
            let _e344 = s_2;
            let _e348 = vec4<f32>(_e342.x, _e342.y, _e343, _e344.z);
            let _e353 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e348.xy, i32(_e348.z), _e348.w);
            acc = (_e341 + _e353);
            let _e355 = acc;
            let _e356 = uv3_;
            let _e357 = layer_1;
            let _e358 = s_2;
            let _e362 = vec4<f32>(_e356.x, _e356.y, _e357, _e358.z);
            let _e367 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e362.xy, i32(_e362.z), _e362.w);
            acc = (_e355 + _e367);
            let _e369 = acc;
            return (_e369 * 0.25f);
        }
    }
    let _e372 = uv_4;
    uvc = clamp(_e372, vec2(0.0005f), vec2(0.9995f));
    let _e379 = uvc;
    let _e380 = layer_1;
    let _e381 = s_2;
    let _e385 = vec4<f32>(_e379.x, _e379.y, _e380, _e381.z);
    let _e390 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e385.xy, i32(_e385.z), _e385.w);
    return _e390;
}

fn sample_cascade_pcss(s_3: vec4<f32>, layer_2: f32, pcss_mode: f32, cascade_scale: f32, is_far_2: bool) -> f32 {
    var s_4: vec4<f32>;
    var layer_3: f32;
    var pcss_mode_1: f32;
    var cascade_scale_1: f32;
    var is_far_3: bool;
    var uv_5: vec2<f32>;
    var texel: f32;
    var local_11: f32;
    var ang: f32;
    var local_12: f32;
    var search_r: f32;
    var search_uv: f32;
    var blocker_sum: f32 = 0f;
    var blockers: i32 = 0i;
    var uvc_1: vec2<f32>;
    var d_center: f32;
    var i_2: i32 = 0i;
    var r: f32;
    var th: f32;
    var o: vec2<f32>;
    var suv: vec2<f32>;
    var d_4: f32;
    var avg_blocker: f32;
    var inv_depth_span: f32;
    var local_13: f32;
    var depth_span_m: f32;
    var blocker_dist_m: f32;
    var local_14: f32;
    var max_r: f32;
    var penumbra: f32;
    var filter_uv: f32;
    var local_15: i32;
    var taps: i32;
    var inv_taps: f32;
    var lit: f32 = 0f;
    var i_3: i32 = 0i;
    var r_1: f32;
    var th_1: f32;
    var o_1: vec2<f32>;
    var suv_1: vec2<f32>;

    s_4 = s_3;
    layer_3 = layer_2;
    pcss_mode_1 = pcss_mode;
    cascade_scale_1 = cascade_scale;
    is_far_3 = is_far_2;
    let _e231 = pcss_mode_1;
    if ((!(kEnablePcss) || kMobileFast) || (_e231 < 0.5f)) {
        let _e235 = s_4;
        let _e236 = layer_3;
        let _e237 = is_far_3;
        let _e238 = sample_cascade_pcf(_e235, _e236, _e237);
        return _e238;
    }
    let _e239 = s_4;
    uv_5 = ((_e239.xy * 0.5f) + vec2(0.5f));
    let _e247 = frame;
    texel = _e247.shadow.y;
    let _e251 = frame;
    if (_e251.phase_b_params.z > 0.0001f) {
        let _e257 = dither_threshold();
        let _e258 = frame;
        local_11 = (6.2831855f * fract((_e257 + (_e258.phase_b_params.z * 0.618034f))));
    } else {
        local_11 = 0.7853982f;
    }
    let _e268 = local_11;
    ang = _e268;
    let _e270 = pcss_mode_1;
    if (_e270 > 1.5f) {
        local_12 = 6.5f;
    } else {
        local_12 = 5f;
    }
    let _e276 = local_12;
    let _e277 = cascade_scale_1;
    search_r = (_e276 * _e277);
    let _e280 = texel;
    let _e281 = search_r;
    search_uv = (_e280 * _e281);
    let _e288 = uv_5;
    uvc_1 = clamp(_e288, vec2(0.0005f), vec2(0.9995f));
    let _e295 = uvc_1;
    let _e296 = layer_3;
    let _e299 = vec3<f32>(_e295.x, _e295.y, _e296);
    let _e303 = textureSample(shadow_depth_raw_tex, shadow_depth_raw_smp, _e299.xy, i32(_e299.z));
    d_center = _e303.x;
    let _e306 = d_center;
    let _e307 = s_4;
    if (_e306 < (_e307.z - 0.0002f)) {
        {
            let _e312 = blocker_sum;
            let _e313 = d_center;
            blocker_sum = (_e312 + _e313);
            let _e315 = blockers;
            blockers = (_e315 + 1i);
        }
    }
    loop {
        let _e320 = i_2;
        if !((_e320 < 8i)) {
            break;
        }
        {
            let _e327 = i_2;
            r = sqrt(((f32(_e327) + 0.5f) * 0.125f));
            let _e335 = i_2;
            let _e339 = ang;
            th = ((f32(_e335) * 2.3999631f) + _e339);
            let _e342 = th;
            let _e344 = th;
            let _e347 = r;
            let _e348 = search_uv;
            o = (vec2<f32>(cos(_e342), sin(_e344)) * (_e347 * _e348));
            let _e352 = uv_5;
            let _e353 = o;
            suv = clamp((_e352 + _e353), vec2(0.0005f), vec2(0.9995f));
            let _e361 = suv;
            let _e362 = layer_3;
            let _e365 = vec3<f32>(_e361.x, _e361.y, _e362);
            let _e369 = textureSample(shadow_depth_raw_tex, shadow_depth_raw_smp, _e365.xy, i32(_e365.z));
            d_4 = _e369.x;
            let _e372 = d_4;
            let _e373 = s_4;
            if (_e372 < (_e373.z - 0.00025f)) {
                {
                    let _e378 = blocker_sum;
                    let _e379 = d_4;
                    blocker_sum = (_e378 + _e379);
                    let _e381 = blockers;
                    blockers = (_e381 + 1i);
                }
            }
        }
        continuing {
            let _e324 = i_2;
            i_2 = (_e324 + 1i);
        }
    }
    let _e384 = blockers;
    if (_e384 == 0i) {
        {
            let _e387 = uvc_1;
            let _e388 = layer_3;
            let _e389 = s_4;
            let _e393 = vec4<f32>(_e387.x, _e387.y, _e388, _e389.z);
            let _e398 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e393.xy, i32(_e393.z), _e393.w);
            return _e398;
        }
    }
    let _e399 = blocker_sum;
    let _e400 = blockers;
    avg_blocker = (_e399 / f32(_e400));
    let _e407 = frame.shadow_matrix[0];
    let _e412 = frame.shadow_matrix[1];
    let _e417 = frame.shadow_matrix[2];
    inv_depth_span = length(vec3<f32>(_e407.z, _e412.z, _e417.z));
    let _e422 = inv_depth_span;
    if (_e422 > 0.000001f) {
        let _e426 = inv_depth_span;
        local_13 = (1f / _e426);
    } else {
        local_13 = 720f;
    }
    let _e430 = local_13;
    depth_span_m = _e430;
    let _e432 = s_4;
    let _e434 = avg_blocker;
    let _e438 = depth_span_m;
    blocker_dist_m = (max((_e432.z - _e434), 0f) * _e438);
    let _e441 = pcss_mode_1;
    if (_e441 > 1.5f) {
        local_14 = 8.5f;
    } else {
        local_14 = 6f;
    }
    let _e447 = local_14;
    max_r = _e447;
    let _e449 = blocker_dist_m;
    let _e452 = cascade_scale_1;
    let _e455 = max_r;
    penumbra = clamp(((_e449 * 0.62f) * _e452), 0.85f, _e455);
    let _e458 = texel;
    let _e459 = penumbra;
    filter_uv = (_e458 * _e459);
    let _e462 = pcss_mode_1;
    if (_e462 > 1.5f) {
        local_15 = 16i;
    } else {
        local_15 = 12i;
    }
    let _e468 = local_15;
    taps = _e468;
    let _e471 = taps;
    inv_taps = (1f / f32(_e471));
    loop {
        let _e479 = i_3;
        let _e480 = taps;
        if !((_e479 < _e480)) {
            break;
        }
        {
            let _e486 = i_3;
            let _e490 = inv_taps;
            r_1 = sqrt(((f32(_e486) + 0.5f) * _e490));
            let _e494 = i_3;
            let _e498 = ang;
            th_1 = ((f32(_e494) * 2.3999631f) + _e498);
            let _e501 = th_1;
            let _e503 = th_1;
            let _e506 = r_1;
            let _e507 = filter_uv;
            o_1 = (vec2<f32>(cos(_e501), sin(_e503)) * (_e506 * _e507));
            let _e511 = uv_5;
            let _e512 = o_1;
            suv_1 = clamp((_e511 + _e512), vec2(0.0005f), vec2(0.9995f));
            let _e520 = lit;
            let _e521 = suv_1;
            let _e522 = layer_3;
            let _e523 = s_4;
            let _e527 = vec4<f32>(_e521.x, _e521.y, _e522, _e523.z);
            let _e532 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e527.xy, i32(_e527.z), _e527.w);
            lit = (_e520 + _e532);
        }
        continuing {
            let _e483 = i_3;
            i_3 = (_e483 + 1i);
        }
    }
    let _e534 = lit;
    let _e535 = inv_taps;
    return (_e534 * _e535);
}

fn decode_shadow_color() -> vec3<f32> {
    var bits: u32;

    let _e219 = frame;
    if (_e219.track_shadow_color.w > 0.5f) {
        let _e224 = frame;
        return clamp(_e224.track_shadow_color.xyz, vec3(0f), vec3(1f));
    }
    let _e232 = frame;
    bits = bitcast<u32>(_e232.shadow_bias.w);
    let _e237 = bits;
    if ((_e237 >> 24u) != 63u) {
        return vec3(1f);
    }
    let _e244 = bits;
    let _e248 = bits;
    let _e254 = bits;
    return (vec3<f32>(f32((_e244 & 255u)), f32(((_e248 >> 8u) & 255u)), f32(((_e254 >> 16u) & 255u))) * 0.003921569f);
}

fn shadow_ambient_tint(occluded: f32) -> vec3<f32> {
    var occluded_1: f32;
    var sc: vec3<f32>;
    var luma: f32;
    var local_16: vec3<f32>;
    var chroma: vec3<f32>;
    var depth: f32;

    occluded_1 = occluded;
    let _e221 = occluded_1;
    if (_e221 <= 0.001f) {
        return vec3(1f);
    }
    let _e226 = decode_shadow_color();
    sc = _e226;
    let _e228 = sc;
    luma = dot(_e228, vec3<f32>(0.2126f, 0.7152f, 0.0722f));
    let _e235 = luma;
    if (_e235 > 0.01f) {
        let _e238 = sc;
        let _e239 = luma;
        local_16 = clamp((_e238 / vec3(_e239)), vec3(0.65f), vec3(1.35f));
    } else {
        local_16 = vec3(1f);
    }
    let _e250 = local_16;
    chroma = _e250;
    let _e254 = luma;
    depth = mix(0.88f, 1f, clamp(_e254, 0f, 1f));
    let _e262 = chroma;
    let _e263 = depth;
    let _e265 = occluded_1;
    return mix(vec3(1f), (_e262 * _e263), vec3(clamp(_e265, 0f, 1f)));
}

fn select_sun_cascade(p_8: vec3<f32>, n: vec3<f32>, out_sc: ptr<function, vec4<f32>>, out_layer: ptr<function, f32>, out_c_scale: ptr<function, f32>, out_fade: ptr<function, f32>, out_use_pcss: ptr<function, bool>, out_sc2_: ptr<function, vec4<f32>>, out_layer2_: ptr<function, f32>, out_blend: ptr<function, f32>) -> bool {
    var p_9: vec3<f32>;
    var n_1: vec3<f32>;
    var three_c: bool;
    var nh: vec3<f32>;
    var sn: vec4<f32>;
    var edge_n: f32;
    var near_ok: bool;
    var sm: vec4<f32>;
    var edge_m: f32;
    var sm_1: vec4<f32>;
    var edge_m_1: f32;
    var mid_ok: bool;
    var sf: vec4<f32>;
    var edge_f: f32;
    var sf_1: vec4<f32>;
    var edge_f_1: f32;
    var sf_2: vec4<f32>;
    var edge_f_2: f32;
    var sf_3: vec4<f32>;
    var edge_f_3: f32;

    p_9 = p_8;
    n_1 = n;
    (*out_sc) = vec4(0f);
    (*out_layer) = 0f;
    (*out_c_scale) = 1f;
    (*out_fade) = 0f;
    (*out_use_pcss) = true;
    (*out_sc2_) = vec4(0f);
    (*out_layer2_) = 0f;
    (*out_blend) = 0f;
    let _e241 = frame;
    if (_e241.shadow.x < 0.5f) {
        return false;
    }
    let _e247 = frame;
    three_c = (kThreeCascades && (_e247.shadow_mid_bias.y > 0.5f));
    let _e254 = n_1;
    nh = vec3<f32>(_e254);
    let _e257 = frame;
    let _e259 = p_9;
    let _e260 = nh;
    let _e261 = frame;
    let _e265 = (_e259 + (_e260 * _e261.shadow_bias.x));
    sn = (_e257.shadow_matrix * vec4<f32>(_e265.x, _e265.y, _e265.z, 1f));
    let _e273 = sn;
    let _e276 = sn;
    edge_n = max(abs(_e273.x), abs(_e276.y));
    let _e281 = edge_n;
    let _e284 = sn;
    let _e289 = sn;
    near_ok = (((_e281 < 1f) && (_e284.z > 0f)) && (_e289.z < 1f));
    let _e295 = three_c;
    if _e295 {
        {
            let _e296 = near_ok;
            if _e296 {
                {
                    let _e297 = sn;
                    (*out_sc) = _e297;
                    let _e298 = edge_n;
                    if (_e298 >= 0.8f) {
                        {
                            let _e301 = frame;
                            let _e303 = p_9;
                            let _e304 = nh;
                            let _e305 = frame;
                            let _e309 = (_e303 + (_e304 * _e305.shadow_mid_bias.x));
                            sm = (_e301.shadow_matrix_mid * vec4<f32>(_e309.x, _e309.y, _e309.z, 1f));
                            let _e317 = sm;
                            let _e320 = sm;
                            edge_m = max(abs(_e317.x), abs(_e320.y));
                            let _e325 = edge_m;
                            let _e328 = sm;
                            let _e333 = sm;
                            if (((_e325 < 1f) && (_e328.z > 0f)) && (_e333.z < 1f)) {
                                {
                                    let _e338 = sm;
                                    (*out_sc2_) = _e338;
                                    (*out_layer2_) = 1f;
                                    let _e342 = edge_n;
                                    (*out_blend) = smoothstep(0.8f, 0.98f, _e342);
                                }
                            }
                        }
                    }
                    return true;
                }
            }
            let _e345 = frame;
            let _e347 = p_9;
            let _e348 = nh;
            let _e349 = frame;
            let _e353 = (_e347 + (_e348 * _e349.shadow_mid_bias.x));
            sm_1 = (_e345.shadow_matrix_mid * vec4<f32>(_e353.x, _e353.y, _e353.z, 1f));
            let _e361 = sm_1;
            let _e364 = sm_1;
            edge_m_1 = max(abs(_e361.x), abs(_e364.y));
            let _e369 = edge_m_1;
            let _e372 = sm_1;
            let _e377 = sm_1;
            mid_ok = (((_e369 < 1f) && (_e372.z > 0f)) && (_e377.z < 1f));
            let _e383 = mid_ok;
            if _e383 {
                {
                    let _e384 = sm_1;
                    (*out_sc) = _e384;
                    (*out_layer) = 1f;
                    (*out_c_scale) = 0.35f;
                    let _e387 = edge_m_1;
                    if (_e387 >= 0.8f) {
                        {
                            let _e390 = frame;
                            let _e392 = p_9;
                            let _e393 = nh;
                            let _e394 = frame;
                            let _e398 = (_e392 + (_e393 * _e394.shadow_far_bias.x));
                            sf = (_e390.shadow_matrix_far * vec4<f32>(_e398.x, _e398.y, _e398.z, 1f));
                            let _e406 = sf;
                            let _e409 = sf;
                            edge_f = max(abs(_e406.x), abs(_e409.y));
                            let _e414 = edge_f;
                            let _e417 = sf;
                            let _e422 = sf;
                            if (((_e414 < 1f) && (_e417.z > 0f)) && (_e422.z < 1f)) {
                                {
                                    let _e427 = sf;
                                    (*out_sc2_) = _e427;
                                    (*out_layer2_) = 2f;
                                    let _e431 = edge_m_1;
                                    (*out_blend) = smoothstep(0.8f, 0.98f, _e431);
                                }
                            }
                        }
                    }
                    return true;
                }
            }
            let _e434 = frame;
            let _e436 = p_9;
            let _e437 = nh;
            let _e438 = frame;
            let _e442 = (_e436 + (_e437 * _e438.shadow_far_bias.x));
            sf_1 = (_e434.shadow_matrix_far * vec4<f32>(_e442.x, _e442.y, _e442.z, 1f));
            let _e450 = sf_1;
            let _e453 = sf_1;
            edge_f_1 = max(abs(_e450.x), abs(_e453.y));
            let _e458 = edge_f_1;
            let _e461 = sf_1;
            let _e466 = sf_1;
            if (((_e458 < 1f) && (_e461.z > 0f)) && (_e466.z < 1f)) {
                {
                    let _e471 = sf_1;
                    (*out_sc) = _e471;
                    (*out_layer) = 2f;
                    let _e475 = edge_f_1;
                    (*out_fade) = smoothstep(0.88f, 1f, _e475);
                    (*out_use_pcss) = false;
                    return true;
                }
            }
            return false;
        }
    }
    let _e480 = frame;
    if (_e480.shadow_far_bias.y > 0.5f) {
        {
            let _e485 = near_ok;
            if _e485 {
                {
                    let _e486 = sn;
                    (*out_sc) = _e486;
                    let _e487 = edge_n;
                    if (_e487 >= 0.78f) {
                        {
                            let _e490 = frame;
                            let _e492 = p_9;
                            let _e493 = nh;
                            let _e494 = frame;
                            let _e498 = (_e492 + (_e493 * _e494.shadow_far_bias.x));
                            sf_2 = (_e490.shadow_matrix_far * vec4<f32>(_e498.x, _e498.y, _e498.z, 1f));
                            let _e506 = sf_2;
                            let _e509 = sf_2;
                            edge_f_2 = max(abs(_e506.x), abs(_e509.y));
                            let _e514 = edge_f_2;
                            let _e517 = sf_2;
                            let _e522 = sf_2;
                            if (((_e514 < 1f) && (_e517.z > 0f)) && (_e522.z < 1f)) {
                                {
                                    let _e527 = sf_2;
                                    (*out_sc2_) = _e527;
                                    (*out_layer2_) = 1f;
                                    let _e531 = edge_n;
                                    (*out_blend) = smoothstep(0.78f, 0.98f, _e531);
                                }
                            }
                        }
                    }
                    return true;
                }
            }
            let _e534 = frame;
            let _e536 = p_9;
            let _e537 = nh;
            let _e538 = frame;
            let _e542 = (_e536 + (_e537 * _e538.shadow_far_bias.x));
            sf_3 = (_e534.shadow_matrix_far * vec4<f32>(_e542.x, _e542.y, _e542.z, 1f));
            let _e550 = sf_3;
            let _e553 = sf_3;
            edge_f_3 = max(abs(_e550.x), abs(_e553.y));
            let _e558 = edge_f_3;
            let _e561 = sf_3;
            let _e566 = sf_3;
            if (((_e558 < 1f) && (_e561.z > 0f)) && (_e566.z < 1f)) {
                {
                    let _e571 = sf_3;
                    (*out_sc) = _e571;
                    (*out_layer) = 1f;
                    let _e575 = edge_f_3;
                    (*out_fade) = smoothstep(0.88f, 1f, _e575);
                    (*out_use_pcss) = false;
                    return true;
                }
            }
            return false;
        }
    }
    let _e580 = near_ok;
    if !(_e580) {
        return false;
    }
    let _e583 = sn;
    (*out_sc) = _e583;
    let _e586 = edge_n;
    (*out_fade) = smoothstep(0.8f, 1f, _e586);
    return true;
}

fn sun_shadow_fast_1tap(p_10: vec3<f32>, n_2: vec3<f32>) -> f32 {
    var p_11: vec3<f32>;
    var n_3: vec3<f32>;
    var nh_1: vec3<f32>;
    var sn_1: vec4<f32>;
    var edge_n_1: f32;
    var uvc_2: vec2<f32>;
    var lit_1: f32;
    var sf_4: vec4<f32>;
    var edge_f_4: f32;
    var uvc_3: vec2<f32>;
    var lit_2: f32;

    p_11 = p_10;
    n_3 = n_2;
    let _e223 = frame;
    if (_e223.shadow.x < 0.5f) {
        return 1f;
    }
    let _e229 = n_3;
    nh_1 = vec3<f32>(_e229);
    let _e232 = frame;
    let _e234 = p_11;
    let _e235 = nh_1;
    let _e236 = frame;
    let _e240 = (_e234 + (_e235 * _e236.shadow_bias.x));
    sn_1 = (_e232.shadow_matrix * vec4<f32>(_e240.x, _e240.y, _e240.z, 1f));
    let _e248 = sn_1;
    let _e251 = sn_1;
    edge_n_1 = max(abs(_e248.x), abs(_e251.y));
    let _e256 = edge_n_1;
    let _e259 = sn_1;
    let _e264 = sn_1;
    if (((_e256 < 1f) && (_e259.z > 0f)) && (_e264.z < 1f)) {
        {
            let _e269 = sn_1;
            uvc_2 = clamp(((_e269.xy * 0.5f) + vec2(0.5f)), vec2(0.0005f), vec2(0.9995f));
            let _e282 = uvc_2;
            let _e284 = sn_1;
            let _e288 = vec4<f32>(_e282.x, _e282.y, 0f, _e284.z);
            let _e293 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e288.xy, i32(_e288.z), _e288.w);
            lit_1 = _e293;
            let _e295 = frame;
            if (_e295.shadow_far_bias.y <= 0.5f) {
                {
                    let _e300 = lit_1;
                    let _e304 = edge_n_1;
                    lit_1 = mix(_e300, 1f, smoothstep(0.8f, 1f, _e304));
                }
            }
            let _e307 = lit_1;
            return _e307;
        }
    }
    let _e308 = frame;
    if (_e308.shadow_far_bias.y > 0.5f) {
        {
            let _e313 = frame;
            let _e315 = p_11;
            let _e316 = nh_1;
            let _e317 = frame;
            let _e321 = (_e315 + (_e316 * _e317.shadow_far_bias.x));
            sf_4 = (_e313.shadow_matrix_far * vec4<f32>(_e321.x, _e321.y, _e321.z, 1f));
            let _e329 = sf_4;
            let _e332 = sf_4;
            edge_f_4 = max(abs(_e329.x), abs(_e332.y));
            let _e337 = edge_f_4;
            let _e340 = sf_4;
            let _e345 = sf_4;
            if (((_e337 < 1f) && (_e340.z > 0f)) && (_e345.z < 1f)) {
                {
                    let _e350 = sf_4;
                    uvc_3 = clamp(((_e350.xy * 0.5f) + vec2(0.5f)), vec2(0.0005f), vec2(0.9995f));
                    let _e363 = uvc_3;
                    let _e365 = sf_4;
                    let _e369 = vec4<f32>(_e363.x, _e363.y, 1f, _e365.z);
                    let _e374 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e369.xy, i32(_e369.z), _e369.w);
                    lit_2 = _e374;
                    let _e376 = lit_2;
                    let _e380 = edge_f_4;
                    return mix(_e376, 1f, smoothstep(0.88f, 1f, _e380));
                }
            }
        }
    }
    return 1f;
}

fn sun_shadow(p_12: vec3<f32>, n_4: vec3<f32>, allow_pcss: bool, fast_1tap: bool) -> f32 {
    var p_13: vec3<f32>;
    var n_5: vec3<f32>;
    var allow_pcss_1: bool;
    var fast_1tap_1: bool;
    var sc_1: vec4<f32>;
    var sc2_: vec4<f32>;
    var layer_4: f32;
    var layer2_: f32;
    var c_scale: f32;
    var fade_out: f32;
    var blend: f32;
    var use_pcss: bool;
    var local_17: f32;
    var pcss_mode_2: f32;
    var lit_3: f32;

    p_13 = p_12;
    n_5 = n_4;
    allow_pcss_1 = allow_pcss;
    fast_1tap_1 = fast_1tap;
    let _e229 = fast_1tap_1;
    let _e230 = frame;
    if ((kMobileFast && !(kThreeCascades)) && (_e229 || (_e230.shadow.w <= 1.5f))) {
        let _e237 = p_13;
        let _e238 = n_5;
        let _e239 = sun_shadow_fast_1tap(_e237, _e238);
        return _e239;
    }
    let _e248 = p_13;
    let _e249 = n_5;
    let _e266 = select_sun_cascade(_e248, _e249, (&sc_1), (&layer_4), (&c_scale), (&fade_out), (&use_pcss), (&sc2_), (&layer2_), (&blend));
    if !(_e266) {
        return 1f;
    }
    let _e269 = allow_pcss_1;
    let _e270 = use_pcss;
    if (_e269 && _e270) {
        let _e272 = frame;
        local_17 = _e272.shadow_mid_bias.z;
    } else {
        local_17 = 0f;
    }
    let _e277 = local_17;
    pcss_mode_2 = _e277;
    let _e279 = sc_1;
    let _e280 = layer_4;
    let _e281 = pcss_mode_2;
    let _e282 = c_scale;
    let _e283 = fast_1tap_1;
    let _e284 = use_pcss;
    let _e287 = sample_cascade_pcss(_e279, _e280, _e281, _e282, (_e283 || !(_e284)));
    lit_3 = _e287;
    let _e289 = blend;
    if (_e289 > 0.001f) {
        {
            let _e292 = lit_3;
            let _e293 = sc2_;
            let _e294 = layer2_;
            let _e296 = sample_cascade_pcf(_e293, _e294, true);
            let _e297 = blend;
            lit_3 = mix(_e292, _e296, _e297);
        }
    }
    let _e299 = lit_3;
    let _e301 = fade_out;
    return clamp(mix(_e299, 1f, _e301), 0f, 1f);
}

fn sun_shadow_pcf(p_14: vec3<f32>, n_6: vec3<f32>) -> f32 {
    var p_15: vec3<f32>;
    var n_7: vec3<f32>;
    var sc_2: vec4<f32>;
    var sc2_1: vec4<f32>;
    var layer_5: f32;
    var layer2_1: f32;
    var c_scale_1: f32;
    var fade_out_1: f32;
    var blend_1: f32;
    var use_pcss_1: bool;
    var lit_4: f32;

    p_15 = p_14;
    n_7 = n_6;
    let _e231 = p_15;
    let _e232 = n_7;
    let _e249 = select_sun_cascade(_e231, _e232, (&sc_2), (&layer_5), (&c_scale_1), (&fade_out_1), (&use_pcss_1), (&sc2_1), (&layer2_1), (&blend_1));
    if !(_e249) {
        return 1f;
    }
    let _e252 = sc_2;
    let _e253 = layer_5;
    let _e254 = use_pcss_1;
    let _e256 = sample_cascade_pcf(_e252, _e253, !(_e254));
    lit_4 = _e256;
    let _e258 = blend_1;
    if (_e258 > 0.001f) {
        {
            let _e261 = lit_4;
            let _e262 = sc2_1;
            let _e263 = layer2_1;
            let _e265 = sample_cascade_pcf(_e262, _e263, true);
            let _e266 = blend_1;
            lit_4 = mix(_e261, _e265, _e266);
        }
    }
    let _e268 = lit_4;
    let _e270 = fade_out_1;
    return clamp(mix(_e268, 1f, _e270), 0f, 1f);
}

fn perturb_normal_dxy_dp_duv(n_8: vec3<f32>, dp1_: vec3<f32>, dp2_: vec3<f32>, duv1_: vec2<f32>, duv2_: vec2<f32>, dxy: vec2<f32>) -> vec3<f32> {
    var n_9: vec3<f32>;
    var dp1_1: vec3<f32>;
    var dp2_1: vec3<f32>;
    var duv1_1: vec2<f32>;
    var duv2_1: vec2<f32>;
    var dxy_1: vec2<f32>;
    var dxy_h: vec2<f32>;
    var nz: f32;
    var nh_2: vec3<f32>;
    var dp2perp: vec3<f32>;
    var dp1perp: vec3<f32>;
    var T: vec3<f32>;
    var B: vec3<f32>;
    var invmax: f32;
    var sx: f32;
    var sy: f32;
    var r_2: vec3<f32>;
    var rl2_: f32;
    var local_18: vec3<f32>;

    n_9 = n_8;
    dp1_1 = dp1_;
    dp2_1 = dp2_;
    duv1_1 = duv1_;
    duv2_1 = duv2_;
    dxy_1 = dxy;
    let _e231 = dxy_1;
    dxy_h = vec2<f32>(_e231);
    let _e235 = dxy_h;
    let _e236 = dxy_h;
    nz = sqrt(max((1f - dot(_e235, _e236)), 0.01f));
    let _e243 = n_9;
    nh_2 = vec3<f32>(_e243);
    let _e246 = dp2_1;
    let _e247 = nh_2;
    dp2perp = cross(_e246, _e247);
    let _e250 = nh_2;
    let _e251 = dp1_1;
    dp1perp = cross(_e250, _e251);
    let _e254 = dp2perp;
    let _e255 = duv1_1;
    let _e258 = dp1perp;
    let _e259 = duv2_1;
    T = ((_e254 * _e255.x) + (_e258 * _e259.x));
    let _e264 = dp2perp;
    let _e265 = duv1_1;
    let _e268 = dp1perp;
    let _e269 = duv2_1;
    B = ((_e264 * _e265.y) + (_e268 * _e269.y));
    let _e274 = T;
    let _e275 = T;
    let _e277 = B;
    let _e278 = B;
    invmax = inverseSqrt((max(dot(_e274, _e275), dot(_e277, _e278)) + 0.00000001f));
    let _e285 = invmax;
    if (_e285 > 1000f) {
        let _e288 = n_9;
        return _e288;
    }
    let _e289 = dxy_h;
    let _e291 = invmax;
    sx = (_e289.x * _e291);
    let _e294 = dxy_h;
    let _e296 = invmax;
    sy = (_e294.y * _e296);
    let _e299 = T;
    let _e300 = sx;
    let _e302 = B;
    let _e303 = sy;
    let _e306 = nh_2;
    let _e307 = nz;
    r_2 = (((_e299 * _e300) + (_e302 * _e303)) + (_e306 * _e307));
    let _e311 = r_2;
    let _e312 = r_2;
    rl2_ = dot(_e311, _e312);
    let _e315 = rl2_;
    let _e318 = rl2_;
    if ((_e315 > 0.000001f) && (_e318 < 1000000000000f)) {
        let _e322 = r_2;
        let _e323 = rl2_;
        local_18 = vec3<f32>((_e322 * inverseSqrt(_e323)));
    } else {
        let _e327 = n_9;
        local_18 = _e327;
    }
    let _e329 = local_18;
    return _e329;
}

fn perturb_normal_dxy_dp(n_10: vec3<f32>, dp1_2: vec3<f32>, dp2_2: vec3<f32>, uv_6: vec2<f32>, dxy_2: vec2<f32>) -> vec3<f32> {
    var n_11: vec3<f32>;
    var dp1_3: vec3<f32>;
    var dp2_3: vec3<f32>;
    var uv_7: vec2<f32>;
    var dxy_3: vec2<f32>;

    n_11 = n_10;
    dp1_3 = dp1_2;
    dp2_3 = dp2_2;
    uv_7 = uv_6;
    dxy_3 = dxy_2;
    let _e229 = n_11;
    let _e230 = dp1_3;
    let _e231 = dp2_3;
    let _e232 = uv_7;
    let _e233 = dpdx(_e232);
    let _e234 = uv_7;
    let _e235 = dpdy(_e234);
    let _e236 = dxy_3;
    let _e237 = perturb_normal_dxy_dp_duv(_e229, _e230, _e231, _e233, _e235, _e236);
    return _e237;
}

fn perturb_normal_dxy(n_12: vec3<f32>, pos: vec3<f32>, uv_8: vec2<f32>, dxy_4: vec2<f32>) -> vec3<f32> {
    var n_13: vec3<f32>;
    var pos_1: vec3<f32>;
    var uv_9: vec2<f32>;
    var dxy_5: vec2<f32>;

    n_13 = n_12;
    pos_1 = pos;
    uv_9 = uv_8;
    dxy_5 = dxy_4;
    let _e227 = n_13;
    let _e228 = pos_1;
    let _e229 = dpdx(_e228);
    let _e230 = pos_1;
    let _e231 = dpdy(_e230);
    let _e232 = uv_9;
    let _e233 = dxy_5;
    let _e234 = perturb_normal_dxy_dp(_e227, _e229, _e231, _e232, _e233);
    return _e234;
}

fn perturb_normal(n_14: vec3<f32>, pos_2: vec3<f32>, uv_10: vec2<f32>, nm_xy: vec2<f32>) -> vec3<f32> {
    var n_15: vec3<f32>;
    var pos_3: vec3<f32>;
    var uv_11: vec2<f32>;
    var nm_xy_1: vec2<f32>;

    n_15 = n_14;
    pos_3 = pos_2;
    uv_11 = uv_10;
    nm_xy_1 = nm_xy;
    let _e227 = n_15;
    let _e228 = pos_3;
    let _e229 = uv_11;
    let _e230 = nm_xy_1;
    let _e236 = perturb_normal_dxy(_e227, _e228, _e229, ((_e230 * 2f) - vec2(1f)));
    return _e236;
}

fn render_to_game_dir(d_5: vec3<f32>) -> vec3<f32> {
    var d_6: vec3<f32>;

    d_6 = d_5;
    let _e221 = d_6;
    let _e222 = frame;
    let _e226 = d_6;
    let _e227 = frame;
    let _e231 = d_6;
    let _e232 = frame;
    return normalize(vec3<f32>(dot(_e221, _e222.env_basis_x.xyz), dot(_e226, _e227.env_basis_y.xyz), dot(_e231, _e232.env_basis_z.xyz)));
}

fn hex_hash22_(p_16: vec2<f32>) -> vec2<f32> {
    var p_17: vec2<f32>;
    var p3_: vec3<f32>;

    p_17 = p_16;
    let _e221 = p_17;
    p3_ = fract((vec3<f32>(_e221.xyx) * vec3<f32>(0.1031f, 0.103f, 0.0973f)));
    let _e231 = p3_;
    let _e232 = p3_;
    let _e233 = p3_;
    p3_ = (_e231 + vec3(dot(_e232, (_e233.yzx + vec3(33.33f)))));
    let _e241 = p3_;
    let _e243 = p3_;
    let _e246 = p3_;
    return fract(((_e241.xx + _e243.yz) * _e246.zy));
}

fn hex_rot_v(cs: vec2<f32>, v_1: vec2<f32>) -> vec2<f32> {
    var cs_1: vec2<f32>;
    var v_2: vec2<f32>;

    cs_1 = cs;
    v_2 = v_1;
    let _e223 = cs_1;
    let _e225 = v_2;
    let _e228 = cs_1;
    let _e230 = v_2;
    let _e234 = cs_1;
    let _e237 = v_2;
    let _e240 = cs_1;
    let _e242 = v_2;
    return vec2<f32>(((_e223.x * _e225.x) + (_e228.y * _e230.y)), ((-(_e234.y) * _e237.x) + (_e240.x * _e242.y)));
}

fn hex_rot_t(cs_2: vec2<f32>, v_3: vec2<f32>) -> vec2<f32> {
    var cs_3: vec2<f32>;
    var v_4: vec2<f32>;

    cs_3 = cs_2;
    v_4 = v_3;
    let _e223 = cs_3;
    let _e225 = v_4;
    let _e228 = cs_3;
    let _e230 = v_4;
    let _e234 = cs_3;
    let _e236 = v_4;
    let _e239 = cs_3;
    let _e241 = v_4;
    return vec2<f32>(((_e223.x * _e225.x) - (_e228.y * _e230.y)), ((_e234.y * _e236.x) + (_e239.x * _e241.y)));
}

fn hex_tile_setup(uv_12: vec2<f32>, base_w: ptr<function, vec3<f32>>) -> HexTileSample {
    var uv_13: vec2<f32>;
    var kScale: f32 = 0.65f;
    var st: vec2<f32>;
    var to_grid: mat2x2<f32> = mat2x2<f32>(vec2<f32>(1f, 0f), vec2<f32>(-0.57735026f, 1.1547005f));
    var g: vec2<f32>;
    var gi: vec2<f32>;
    var gf: vec2<f32>;
    var v1_: vec2<f32>;
    var v2_: vec2<f32>;
    var v3_: vec2<f32>;
    var w1_: f32;
    var w2_: f32;
    var w3_: f32;
    var h1_: vec2<f32>;
    var h2_: vec2<f32>;
    var h3_: vec2<f32>;
    var a1_: f32;
    var a2_: f32;
    var a3_: f32;
    var s_5: HexTileSample;

    uv_13 = uv_12;
    let _e224 = uv_13;
    let _e225 = kScale;
    st = (_e224 * _e225);
    let _e237 = to_grid;
    let _e238 = st;
    g = (_e237 * _e238);
    let _e241 = g;
    gi = floor(_e241);
    let _e244 = g;
    gf = fract(_e244);
    let _e253 = gf;
    let _e255 = gf;
    if (_e253.x > _e255.y) {
        {
            let _e258 = gi;
            v1_ = _e258;
            let _e259 = gi;
            v2_ = (_e259 + vec2<f32>(1f, 0f));
            let _e264 = gi;
            v3_ = (_e264 + vec2<f32>(1f, 1f));
            let _e270 = gf;
            w1_ = f32((1f - _e270.x));
            let _e274 = gf;
            let _e276 = gf;
            w2_ = f32((_e274.x - _e276.y));
            let _e280 = gf;
            w3_ = f32(_e280.y);
        }
    } else {
        {
            let _e283 = gi;
            v1_ = _e283;
            let _e284 = gi;
            v2_ = (_e284 + vec2<f32>(0f, 1f));
            let _e289 = gi;
            v3_ = (_e289 + vec2<f32>(1f, 1f));
            let _e295 = gf;
            w1_ = f32((1f - _e295.y));
            let _e299 = gf;
            let _e301 = gf;
            w2_ = f32((_e299.y - _e301.x));
            let _e305 = gf;
            w3_ = f32(_e305.x);
        }
    }
    let _e308 = v1_;
    let _e309 = hex_hash22_(_e308);
    h1_ = _e309;
    let _e311 = v2_;
    let _e312 = hex_hash22_(_e311);
    h2_ = _e312;
    let _e314 = v3_;
    let _e315 = hex_hash22_(_e314);
    h3_ = _e315;
    let _e317 = h1_;
    a1_ = (_e317.x * 6.2831855f);
    let _e322 = h2_;
    a2_ = (_e322.x * 6.2831855f);
    let _e327 = h3_;
    a3_ = (_e327.x * 6.2831855f);
    let _e334 = a1_;
    let _e336 = a1_;
    s_5.cs1_ = vec2<f32>(cos(_e334), sin(_e336));
    let _e340 = a2_;
    let _e342 = a2_;
    s_5.cs2_ = vec2<f32>(cos(_e340), sin(_e342));
    let _e346 = a3_;
    let _e348 = a3_;
    s_5.cs3_ = vec2<f32>(cos(_e346), sin(_e348));
    let _e352 = s_5;
    let _e354 = uv_13;
    let _e355 = hex_rot_v(_e352.cs1_, _e354);
    let _e356 = h1_;
    s_5.uv1_ = (_e355 + _e356);
    let _e359 = s_5;
    let _e361 = uv_13;
    let _e362 = hex_rot_v(_e359.cs2_, _e361);
    let _e363 = h2_;
    s_5.uv2_ = (_e362 + _e363);
    let _e366 = s_5;
    let _e368 = uv_13;
    let _e369 = hex_rot_v(_e366.cs3_, _e368);
    let _e370 = h3_;
    s_5.uv3_ = (_e369 + _e370);
    let _e372 = w1_;
    let _e373 = w2_;
    let _e374 = w3_;
    (*base_w) = pow(max(vec3<f32>(_e372, _e373, _e374), vec3(0f)), vec3(5f));
    let _e382 = s_5;
    return _e382;
}

fn hex_tile_weights(c1_: vec4<f32>, c2_: vec4<f32>, c3_: vec4<f32>, base_w_1: vec3<f32>) -> vec3<f32> {
    var c1_1: vec4<f32>;
    var c2_1: vec4<f32>;
    var c3_1: vec4<f32>;
    var base_w_2: vec3<f32>;
    var lum: vec3<f32>;
    var w: vec3<f32>;

    c1_1 = c1_;
    c2_1 = c2_;
    c3_1 = c3_;
    base_w_2 = base_w_1;
    let _e227 = c1_1;
    let _e234 = c2_1;
    let _e241 = c3_1;
    lum = vec3<f32>(dot(_e227.xyz, vec3<f32>(0.299f, 0.587f, 0.114f)), dot(_e234.xyz, vec3<f32>(0.299f, 0.587f, 0.114f)), dot(_e241.xyz, vec3<f32>(0.299f, 0.587f, 0.114f)));
    let _e250 = base_w_2;
    let _e251 = lum;
    w = (_e250 * exp2((_e251 * 0.5f)));
    let _e257 = w;
    let _e258 = w;
    let _e260 = w;
    let _e263 = w;
    return (_e257 / vec3(max(((_e258.x + _e260.y) + _e263.z), 0.00001f)));
}

fn water_overlay(base_v: vec2<f32>, blend_v: vec2<f32>) -> vec2<f32> {
    var base_v_1: vec2<f32>;
    var blend_v_1: vec2<f32>;

    base_v_1 = base_v;
    blend_v_1 = blend_v;
    let _e224 = base_v_1;
    let _e226 = blend_v_1;
    let _e233 = base_v_1;
    let _e238 = blend_v_1;
    let _e244 = base_v_1;
    return mix(((2f * _e224) * _e226), (vec2(1f) - ((2f * (vec2(1f) - _e233)) * (vec2(1f) - _e238))), step(vec2(0.5f), _e244));
}

fn main_1() {
    var blend_2: u32;
    var flags: u32;
    var need_quad_uv_deriv: bool;
    var need_quad_pos_deriv: bool;
    var local_19: vec3<f32>;
    var dp1_quad: vec3<f32>;
    var local_20: vec3<f32>;
    var dp2_quad: vec3<f32>;
    var local_21: vec2<f32>;
    var uv0_dx_quad: vec2<f32>;
    var local_22: vec2<f32>;
    var uv0_dy_quad: vec2<f32>;
    var need_geom_spec_aa: bool;
    var local_23: vec3<f32>;
    var v_norm_dir: vec3<f32>;
    var local_24: vec3<f32>;
    var dndx_q: vec3<f32>;
    var local_25: vec3<f32>;
    var dndy_q: vec3<f32>;
    var geom_spec_var: f32;
    var early_cutout_t: vec4<f32> = vec4(1f);
    var early_a2c_alpha: f32 = 1f;
    var have_early_cutout: bool = false;
    var local_26: f32;
    var a_fw_e: f32;
    var local_27: f32;
    var swap: f32;
    var has_swap_dither: bool;
    var has_lod_dither: bool = false;
    var door: f32;
    var local_28: bool;
    var s_6: f32;
    var e_4: f32;
    var local_29: bool;
    var bb_up: vec3<f32>;
    var bb_sun: vec3<f32>;
    var bb_to_eye: vec3<f32>;
    var bb_eye_dist: f32;
    var bb_view: vec3<f32>;
    var local_30: vec3<f32>;
    var bb_n: vec3<f32>;
    var local_31: vec3<f32>;
    var bb_sun_col: vec3<f32>;
    var local_32: vec3<f32>;
    var bb_sky_col: vec3<f32>;
    var local_33: vec3<f32>;
    var bb_gnd_col: vec3<f32>;
    var local_34: f32;
    var bb_sh_scale: f32;
    var bb_vc: vec3<f32>;
    var local_35: vec3<f32>;
    var bb_tint: vec3<f32>;
    var bb_albedo: vec3<f32>;
    var bb_ndl: f32;
    var bb_raw_sh: f32 = 1f;
    var local_36: f32;
    var bb_sh_lim: f32;
    var bb_sv: f32;
    var bb_shade: f32;
    var bb_day_bounce: f32;
    var bb_hemi: vec3<f32>;
    var bb_col: vec3<f32>;
    var bb_sss_vis: f32;
    var bb_bsd: f32;
    var local_37: f32;
    var bb_bs: f32;
    var bb_rw: f32;
    var cov_up: vec3<f32>;
    var cov_sun: vec3<f32>;
    var cov_to_eye: vec3<f32>;
    var cov_eye_dist: f32;
    var cov_view: vec3<f32>;
    var local_38: vec3<f32>;
    var cov_n: vec3<f32>;
    var local_39: vec4<f32>;
    var local_40: vec4<f32>;
    var cov_t: vec4<f32>;
    var cvc: vec3<f32>;
    var local_41: f32;
    var cov_ao: f32;
    var local_42: vec3<f32>;
    var cov_sun_col: vec3<f32>;
    var local_43: vec3<f32>;
    var cov_sky_col: vec3<f32>;
    var local_44: vec3<f32>;
    var cov_gnd_col: vec3<f32>;
    var local_45: f32;
    var cov_sh_scale: f32;
    var cov_ndl: f32;
    var cov_raw_sh: f32 = 1f;
    var local_46: f32;
    var cov_sh_lim: f32;
    var cov_shade: f32;
    var cov_is_prop: bool;
    var cov_day_bounce: f32;
    var local_47: vec3<f32>;
    var cov_hemi: vec3<f32>;
    var cov_col: vec3<f32>;
    var cov_sss_vis: f32;
    var cbsd: f32;
    var cbs: f32;
    var crw: f32;
    var chl_count: i32;
    var chl_night: f32;
    var chl_sum: vec3<f32> = vec3(0f);
    var i_4: i32 = 0i;
    var origin: vec3<f32>;
    var range: f32;
    var to_p: vec3<f32>;
    var d2_: f32;
    var c_11: vec4<f32>;
    var buv: vec2<f32>;
    var ck: vec4<f32>;
    var pat: f32;
    var dist: f32;
    var att_u: f32;
    var att: f32;
    var edge: f32;
    var nl_hl: f32;
    var facing: f32;
    var em_f: f32;
    var em_g: f32;
    var em_uv: vec2<f32>;
    var local_48: vec3<f32>;
    var em: vec3<f32>;
    var up_led: vec3<f32>;
    var sun_led: vec3<f32>;
    var t_led: f32;
    var mask_rep: f32;
    var anim_uv: vec2<f32>;
    var emissive_boost: f32 = 1.35f;
    var row_idx: i32 = 7i;
    var beat: f32 = 1f;
    var frame_idx: i32;
    var col_i: i32;
    var row_i: i32;
    var led_rgb: vec3<f32>;
    var mask_rgb: vec3<f32>;
    var mask_luma: f32;
    var led_col: vec3<f32>;
    var local_49: f32;
    var t_lo: f32;
    var g_expected: f32;
    var t_hi: f32;
    var u_heat: f32;
    var srgb_green: vec3<f32> = vec3<f32>(0.08f, 0.84f, 0.56f);
    var srgb_yellow: vec3<f32> = vec3<f32>(0.98f, 0.84f, 0.16f);
    var srgb_orange: vec3<f32> = vec3<f32>(1f, 0.44f, 0.08f);
    var srgb_red: vec3<f32> = vec3<f32>(0.96f, 0.1f, 0.14f);
    var srgb_col: vec3<f32>;
    var kChevronPitch: f32 = 2.6f;
    var kChevronSweep: f32 = 1.05f;
    var au: f32;
    var chev_s: f32;
    var cell_u: f32;
    var phase: f32;
    var aa_s: f32;
    var aa_u: f32;
    var lat_ribbon: f32;
    var spine_soft: f32;
    var edge_frame: f32;
    var wing_taper: f32;
    var back_edge: f32;
    var front_edge: f32;
    var chev_raw: f32;
    var far_filter: f32;
    var chev_mask: f32;
    var chev_lat: f32;
    var chev: f32;
    var lead_rim: f32;
    var highlight: f32;
    var srgb_lit: vec3<f32>;
    var lin_col: vec3<f32>;
    var night_k: f32;
    var tod_gain: f32;
    var brake_presence: f32;
    var ribbon_a: f32;
    var chev_a: f32;
    var shape_a: f32;
    var a_3: f32;
    var local_50: vec3<f32>;
    var encoded: vec3<f32>;
    var c_12: vec3<f32>;
    var encoded_1: vec3<f32>;
    var a_4: f32;
    var up_10: vec3<f32>;
    var sun_8: vec3<f32>;
    var to_eye: vec3<f32>;
    var eye_dist: f32;
    var view: vec3<f32>;
    var n_geom: vec3<f32>;
    var fn_: vec3<f32>;
    var local_51: vec3<f32>;
    var local_52: vec3<f32>;
    var sun_col: vec3<f32>;
    var local_53: vec3<f32>;
    var sky_col: vec3<f32>;
    var local_54: vec3<f32>;
    var gnd_col: vec3<f32>;
    var local_55: f32;
    var shadow_scale: f32;
    var t_sec: f32;
    var wp: vec2<f32>;
    var t_x: vec3<f32>;
    var t_z: vec3<f32>;
    var t_proj: vec3<f32>;
    var local_56: vec3<f32>;
    var t_hat: vec3<f32>;
    var b_hat: vec3<f32>;
    var has_authored_flow_uv: bool;
    var nw: vec3<f32>;
    var wuv_a: vec2<f32>;
    var wuv_b: vec2<f32>;
    var na: vec2<f32>;
    var local_57: vec2<f32>;
    var nb: vec2<f32>;
    var nm: vec2<f32>;
    var t_xy: vec2<f32>;
    var t_zn: f32;
    var n_ts: vec3<f32>;
    var s0_: f32;
    var s1_: f32;
    var grad: vec2<f32>;
    var fresnel: f32;
    var r_dir: vec3<f32>;
    var r_up: f32;
    var local_58: vec3<f32>;
    var refl: vec3<f32>;
    var amb_w: vec3<f32>;
    var e_lit: vec3<f32>;
    var local_59: vec3<f32>;
    var c_deep: vec3<f32>;
    var local_60: vec3<f32>;
    var c_shallow: vec3<f32>;
    var c_body: vec3<f32>;
    var c_base: vec3<f32>;
    var sun_above: f32;
    var h_w: vec3<f32>;
    var nh_3: f32;
    var local_61: f32;
    var shade_w: f32;
    var spec_col: vec3<f32>;
    var w_col: vec3<f32>;
    var local_62: i32;
    var hl_cap_w: i32;
    var hl_count_w: i32;
    var hl_night_w: f32;
    var local_63: f32;
    var hl_w_sum: vec3<f32> = vec3(0f);
    var i_5: i32 = 0i;
    var origin_1: vec3<f32>;
    var range_1: f32;
    var to_p_1: vec3<f32>;
    var d2_1: f32;
    var bdir: vec3<f32>;
    var c_13: vec4<f32>;
    var buv_1: vec2<f32>;
    var ck_1: vec4<f32>;
    var pattern: f32;
    var dist_1: f32;
    var att_1: f32;
    var edge_1: f32;
    var l_w: vec3<f32>;
    var nl_hl_1: f32;
    var facing_1: f32;
    var h_hl: vec3<f32>;
    var spec_hl: f32;
    var beam_c: vec3<f32>;
    var w_enc: vec3<f32>;
    var is_fallback_water: bool;
    var local_64: f32;
    var base_opac: f32;
    var wa: f32;
    var local_65: vec4<f32>;
    var t_1: vec4<f32>;
    var use_hex: bool = false;
    var hex_blend: f32 = 0f;
    var hex_a: HexTileSample;
    var hex_w_a: vec3<f32> = vec3<f32>(1f, 0f, 0f);
    var hex_b: HexTileSample;
    var hex_w_b: vec3<f32> = vec3<f32>(1f, 0f, 0f);
    var uv_b_saved: vec2<f32>;
    var layer_b_w: f32 = 0f;
    var layer_c_w: f32 = 0f;
    var road_spec_mod: f32 = 1f;
    var road_noise_luma: f32 = -1f;
    var a2c_alpha: f32 = 1f;
    var hex_global: bool;
    var ny_w: f32;
    var dist_w: f32;
    var uv_a: vec2<f32>;
    var uv_a_dx: vec2<f32>;
    var uv_a_dy: vec2<f32>;
    var _bw: vec3<f32>;
    var _c1_: vec4<f32>;
    var _c2_: vec4<f32>;
    var _c3_: vec4<f32>;
    var local_66: vec4<f32>;
    var uv_b: vec2<f32>;
    var b_2: vec4<f32>;
    var uv_b_dx: vec2<f32>;
    var uv_b_dy: vec2<f32>;
    var _bw_1: vec3<f32>;
    var _c1_1: vec4<f32>;
    var _c2_1: vec4<f32>;
    var _c3_1: vec4<f32>;
    var sp: vec4<f32>;
    var tc: vec2<f32>;
    var uv_c: vec2<f32>;
    var c_14: vec4<f32>;
    var uv_c_dx: vec2<f32>;
    var uv_c_dy: vec2<f32>;
    var _hs: HexTileSample;
    var _hw: vec3<f32>;
    var _bw_2: vec3<f32>;
    var _c1_2: vec4<f32>;
    var _c2_2: vec4<f32>;
    var _c3_2: vec4<f32>;
    var wc: f32;
    var noise_edge: f32 = 0f;
    var raw_b: f32;
    var edge_mask_b: f32;
    var tc_1: vec2<f32>;
    var uv_c_1: vec2<f32>;
    var c_15: vec4<f32>;
    var uv_c_dx_1: vec2<f32>;
    var uv_c_dy_1: vec2<f32>;
    var _hs_1: HexTileSample;
    var _hw_1: vec3<f32>;
    var _bw_3: vec3<f32>;
    var _c1_3: vec4<f32>;
    var _c2_3: vec4<f32>;
    var _c3_3: vec4<f32>;
    var raw_c: f32;
    var edge_mask_c: f32;
    var local_67: f32;
    var rn_spec: f32;
    var r_mod: vec3<f32>;
    var vc: vec3<f32>;
    var local_68: vec3<f32>;
    var vc_1: vec3<f32>;
    var local_69: vec3<f32>;
    var add_col: vec4<f32>;
    var t_sec_1: f32;
    var base_uv: vec2<f32>;
    var f1_: vec4<f32>;
    var f2_: vec4<f32>;
    var op: vec4<f32>;
    var local_70: f32;
    var sun_above_a: f32;
    var foam_lit: vec3<f32>;
    var add_lin: vec3<f32>;
    var a_fw: f32;
    var local_71: f32;
    var bvc: vec3<f32>;
    var local_72: vec3<f32>;
    var n_16: vec3<f32>;
    var spec_slot_is_norm_b: bool = false;
    var explicit_norm_b: bool;
    var sp_avg: vec4<f32>;
    var local_73: f32;
    var local_74: f32;
    var local_75: f32;
    var nm_near: f32;
    var local_76: f32;
    var local_77: f32;
    var local_78: f32;
    var nm_far: f32;
    var fade_nm: f32;
    var hex_global_nm: bool;
    var nm_uv: vec2<f32>;
    var nm_dp1_: vec3<f32>;
    var nm_dp2_: vec3<f32>;
    var nm_dx: vec2<f32>;
    var nm_dy: vec2<f32>;
    var nm_dxy: vec2<f32>;
    var _n1_: vec2<f32>;
    var _n2_: vec2<f32>;
    var _n3_: vec2<f32>;
    var np: vec3<f32>;
    var nm_strength: f32 = 0.78f;
    var sb_dx: vec2<f32>;
    var sb_dy: vec2<f32>;
    var nm_b_dxy: vec2<f32>;
    var _n1_1: vec2<f32>;
    var _n2_1: vec2<f32>;
    var _n3_1: vec2<f32>;
    var np_b: vec3<f32>;
    var np_h0_: vec3<f32>;
    var np_h1_: vec3<f32>;
    var np_m: vec3<f32>;
    var np_l2_: f32;
    var local_79: vec3<f32>;
    var n_h0_: vec3<f32>;
    var n_h1_: vec3<f32>;
    var n_m: vec3<f32>;
    var n_l2_: f32;
    var local_80: vec3<f32>;
    var spec_mask: f32 = 1f;
    var has_real_spec: bool;
    var sp_uv: vec2<f32>;
    var sp_dx: vec2<f32>;
    var sp_dy: vec2<f32>;
    var sp_sample: vec4<f32>;
    var _s1_: vec4<f32>;
    var _s2_: vec4<f32>;
    var _s3_: vec4<f32>;
    var lm_scale: f32 = 1.4f;
    var ao_floor: f32 = 0.05f;
    var refl_strength: f32 = 0f;
    var lmp: vec2<f32>;
    var ao: f32 = 1f;
    var ndl: f32;
    var raw_shade: f32 = 1f;
    var is_bb_shadow: bool;
    var is_flag_cloth: bool;
    var is_fol_soft: bool;
    var local_81: f32;
    var sh_dist_lim: f32;
    var local_82: vec3<f32>;
    var sh_pos: vec3<f32>;
    var local_83: vec3<f32>;
    var s_val: f32;
    var local_84: f32;
    var local_85: f32;
    var shade: f32;
    var local_86: f32;
    var ibl_amb: f32;
    var is_prop_pix: bool;
    var is_veg_pix: bool;
    var local_87: f32;
    var day_bounce: f32;
    var local_88: f32;
    var local_89: f32;
    var amb_day_gain: f32;
    var local_90: vec3<f32>;
    var hemi_amb: vec3<f32>;
    var emissive_force: f32;
    var has_lm: bool;
    var has_em: bool;
    var lm_irrad: vec3<f32> = vec3(0f);
    var lm_gain: f32;
    var is_terrain_or_road: bool;
    var local_91: f32;
    var vcol_a_dark: f32;
    var albedo_shaded: vec3<f32>;
    var local_92: vec3<f32>;
    var sh_amb_mod: vec3<f32>;
    var local_93: f32;
    var ndl_eff: f32;
    var light: vec3<f32>;
    var colour_4: vec3<f32>;
    var is_tree_foliage: bool;
    var is_foliage_sss: bool;
    var sun_elev_fol: f32;
    var sss_vis: f32;
    var bs_d: f32;
    var local_94: f32;
    var back_scatter: f32;
    var rim_wrap: f32;
    var local_95: f32;
    var sss_gain: f32;
    var fol_sss: vec3<f32>;
    var surf_gloss: f32 = 0f;
    var road_layer_spec: f32 = 0f;
    var road_layer_gloss: f32 = 1f;
    var is_road_pix: bool;
    var inv_b: f32;
    var rb_ratio: f32;
    var gb_ratio: f32;
    var rg_ratio: f32;
    var ochre_mask: f32;
    var local_96: f32;
    var dirt_road: f32;
    var road_asphalt_w: f32;
    var road_day: f32;
    var nv_road: f32;
    var road_refl_dir: vec3<f32>;
    var rs_dot: f32;
    var rs2_: f32;
    var local_97: f32;
    var road_sun_align: f32;
    var road_env_col: vec3<f32>;
    var omv_rd: f32;
    var omv_rd2_: f32;
    var road_env_fres: f32;
    var refl_mask: f32 = 1f;
    var nv_r: f32;
    var r_dir_1: vec3<f32>;
    var r_up_1: f32;
    var refl_mip: f32;
    var local_98: vec3<f32>;
    var env_refl: vec3<f32>;
    var up_fac: f32;
    var bounce_floor: vec3<f32>;
    var omv_r: f32;
    var fres_refl: f32;
    var satin_sheen: vec3<f32>;
    var n_hp: vec3<f32>;
    var v_hp: vec3<f32>;
    var s_hp: vec3<f32>;
    var h_v: vec3<f32>;
    var nv_s: f32;
    var omv_s: f32;
    var omv_s2_: f32;
    var local_99: f32;
    var road_spec_scale: f32;
    var local_100: f32;
    var road_gloss: f32;
    var rp: vec2<f32>;
    var local_101: f32;
    var aa_gloss_cap: f32;
    var eff_gloss_raw: f32;
    var eff_gloss: f32;
    var road_aa_e: f32;
    var local_102: f32;
    var fres_r: f32;
    var nh_r: f32;
    var nh_r2_: f32;
    var road_sun_vis: f32;
    var local_103: f32;
    var broad_spec: f32;
    var spec_r: f32;
    var local_104: f32;
    var nh_g: f32;
    var fres_g: f32;
    var p36_aa: f32;
    var p36_e: f32;
    var spec_g: f32;
    var inv_bt: f32;
    var ochre_t: f32;
    var matte_soil: f32;
    var terrain_layer_spec: f32;
    var terrain_layer_gloss: f32;
    var terrain_gloss_aa: f32;
    var fres: f32;
    var spec: f32;
    var local_105: i32;
    var local_106: i32;
    var hl_cap: i32;
    var hl_count: i32;
    var hl_night: f32;
    var local_107: f32;
    var hl_max_dist: f32;
    var local_108: f32;
    var hl_sum: vec3<f32> = vec3(0f);
    var i_6: i32 = 0i;
    var origin_2: vec3<f32>;
    var range_2: f32;
    var to_p_2: vec3<f32>;
    var d2_2: f32;
    var bdir_1: vec3<f32>;
    var fwd_dot: f32;
    var c_16: vec4<f32>;
    var buv_2: vec2<f32>;
    var ck_2: vec4<f32>;
    var pattern_1: f32;
    var dist_2: f32;
    var att_u_1: f32;
    var local_109: f32;
    var att_2: f32;
    var edge_2: f32;
    var nl_hl_2: f32;
    var facing_2: f32;
    var local_110: vec3<f32>;
    var hl_road_spec: vec3<f32>;
    var local_111: i32;
    var dyn_cap: i32;
    var dyn_count: i32;
    var dyn_diff: vec3<f32> = vec3(0f);
    var dyn_spec: vec3<f32> = vec3(0f);
    var local_112: f32;
    var w_spec_pow: f32;
    var local_113: f32;
    var local_114: f32;
    var local_115: f32;
    var w_spec_gain: f32;
    var local_116: f32;
    var day_sun_w: f32;
    var i_7: i32 = 0i;
    var lpos: vec3<f32>;
    var radius: f32;
    var to_l: vec3<f32>;
    var d2_3: f32;
    var r2_1: f32;
    var dist_3: f32;
    var L: vec3<f32>;
    var ndl_l: f32;
    var ratio: f32;
    var win: f32;
    var att_3: f32;
    var raw_lc: vec3<f32>;
    var is_red_brake: bool;
    var local_117: f32;
    var dyn_day_atten: f32;
    var lcol: vec3<f32>;
    var H_l: vec3<f32>;
    var nh_l: f32;
    var spec_s: f32;
    var lit_flag: f32;
    var em_gain: f32;
    var em_uv_1: vec2<f32>;
    var local_118: vec3<f32>;
    var em_1: vec3<f32>;
    var ip: vec2<f32>;
    var amb: vec3<f32>;
    var local_119: f32;
    var ao_i: f32;
    var crowd_u: f32;
    var c_dark: vec3<f32>;
    var c_light: vec3<f32>;
    var c_def: vec3<f32>;
    var alpha: f32 = 1f;
    var c4_: vec2<f32>;
    var mask_s: vec4<f32>;
    var local_120: f32;
    var mask_val: f32;
    var local_121: f32;
    var noise_v: f32;
    var gain: f32;
    var namp: f32;
    var fade: f32;
    var local_122: f32;
    var encoded_2: vec3<f32>;

    let _e219 = draw;
    blend_2 = (u32((_e219.params.x + 0.5f)) & 3u);
    let _e228 = draw;
    flags = u32(round(_e228.params.y));
    let _e242 = flags;
    need_quad_uv_deriv = (((kWorldPassMode != 4i) && !((kMobileFast && (kWorldPassMode == 2i)))) && (!(kMobileFast) || ((_e242 & 561152u) != 0u)));
    let _e262 = flags;
    need_quad_pos_deriv = (((kWorldPassMode != 4i) && !((kMobileFast && (kWorldPassMode == 2i)))) && (!(kMobileFast) || ((_e262 & kFlagNormalMap) != 0u)));
    let _e269 = need_quad_pos_deriv;
    if _e269 {
        let _e270 = v_position_1;
        let _e271 = dpdx(_e270);
        local_19 = _e271;
    } else {
        local_19 = vec3(0f);
    }
    let _e275 = local_19;
    dp1_quad = _e275;
    let _e277 = need_quad_pos_deriv;
    if _e277 {
        let _e278 = v_position_1;
        let _e279 = dpdy(_e278);
        local_20 = _e279;
    } else {
        local_20 = vec3(0f);
    }
    let _e283 = local_20;
    dp2_quad = _e283;
    let _e285 = need_quad_uv_deriv;
    if _e285 {
        let _e286 = v_uv0_1;
        let _e287 = dpdx(_e286);
        local_21 = _e287;
    } else {
        local_21 = vec2(0f);
    }
    let _e291 = local_21;
    uv0_dx_quad = _e291;
    let _e293 = need_quad_uv_deriv;
    if _e293 {
        let _e294 = v_uv0_1;
        let _e295 = dpdy(_e294);
        local_22 = _e295;
    } else {
        local_22 = vec2(0f);
    }
    let _e299 = local_22;
    uv0_dy_quad = _e299;
    let _e308 = flags;
    need_geom_spec_aa = (((!(kEnvProbe) && (kWorldPassMode != 2i)) && (kWorldPassMode != 4i)) && ((_e308 & 34u) == 0u));
    let _e317 = need_geom_spec_aa;
    let _e318 = v_normal_1;
    let _e319 = v_normal_1;
    if (_e317 && (dot(_e318, _e319) > 0.00000001f)) {
        let _e324 = v_normal_1;
        local_23 = normalize(_e324);
    } else {
        local_23 = vec3<f32>(0f, 1f, 0f);
    }
    let _e331 = local_23;
    v_norm_dir = _e331;
    let _e333 = need_geom_spec_aa;
    if _e333 {
        let _e334 = v_norm_dir;
        let _e335 = dpdx(_e334);
        local_24 = _e335;
    } else {
        local_24 = vec3(0f);
    }
    let _e339 = local_24;
    dndx_q = _e339;
    let _e341 = need_geom_spec_aa;
    if _e341 {
        let _e342 = v_norm_dir;
        let _e343 = dpdy(_e342);
        local_25 = _e343;
    } else {
        local_25 = vec3(0f);
    }
    let _e347 = local_25;
    dndy_q = _e347;
    let _e351 = dndx_q;
    let _e352 = dndx_q;
    let _e354 = dndy_q;
    let _e355 = dndy_q;
    geom_spec_var = min(0.18f, (0.25f * (dot(_e351, _e352) + dot(_e354, _e355))));
    let _e369 = flags;
    if ((((kWorldPassMode != 2i) && (kWorldPassMode != 4i)) && (kWorldPassMode != 5i)) && ((_e369 & kFlagSky) != 0u)) {
        {
            let _e374 = v_position_1;
            let _e376 = draw;
            let _e380 = draw;
            let _e384 = sky_colour(normalize(_e374), normalize(_e376.up.xyz), normalize(_e380.sun.xyz));
            let _e385 = sky_grade(_e384);
            let _e386 = out_rgb(_e385);
            out_color = vec4<f32>(_e386.x, _e386.y, _e386.z, 1f);
            return;
        }
    } else {
        {
            let _e404 = flags;
            let _e409 = blend_2;
            if ((((kWorldPassMode == 2i) || (kWorldPassMode == 4i)) && ((_e404 & kFlagTextured) != 0u)) && (_e409 == kCoverage)) {
                {
                    let _e412 = v_uv0_1;
                    let _e413 = draw;
                    let _e417 = textureSample(albedo_tex, albedo_smp, (_e412 * _e413.tint.xy));
                    early_cutout_t = _e417;
                    if kMobileFast {
                        {
                            let _e418 = early_cutout_t;
                            if (_e418.w >= 0.85f) {
                                local_26 = 1f;
                            } else {
                                let _e423 = early_cutout_t;
                                local_26 = clamp(((_e423.w - 0.36f) * 8f), 0f, 1f);
                            }
                            let _e433 = local_26;
                            early_a2c_alpha = _e433;
                        }
                    } else {
                        {
                            let _e434 = early_cutout_t;
                            let _e436 = fwidth(_e434.w);
                            a_fw_e = clamp(max(_e436, 0.0001f), 0.015f, 0.16f);
                            let _e443 = early_cutout_t;
                            if (_e443.w >= 0.85f) {
                                local_27 = 1f;
                            } else {
                                let _e448 = early_cutout_t;
                                let _e452 = a_fw_e;
                                local_27 = clamp((((_e448.w - 0.42f) / _e452) + 0.5f), 0f, 1f);
                            }
                            let _e460 = local_27;
                            early_a2c_alpha = _e460;
                        }
                    }
                    let _e461 = flags;
                    let _e465 = early_cutout_t;
                    let _e470 = early_a2c_alpha;
                    if ((((_e461 & kFlagAlphaTest) != 0u) && (_e465.w < 0.42f)) || (_e470 <= 0.004f)) {
                        discard;
                    }
                    have_early_cutout = true;
                }
            }
            let _e475 = draw;
            swap = _e475.sun.w;
            let _e479 = swap;
            let _e482 = swap;
            has_swap_dither = ((_e479 < 1.5f) || (_e482 > 2.5f));
            let _e489 = frame;
            if (_e489.world_fade.y > 0f) {
                {
                    let _e494 = flags;
                    if ((_e494 & kFlagBillboard) != 0u) {
                        {
                            let _e498 = v_fade_1;
                            let _e502 = v_fade_1;
                            has_lod_dither = ((_e498.x < 0.999f) || (_e502.y > 0.001f));
                        }
                    } else {
                        if (kWorldPassMode != 4i) {
                            {
                                let _e509 = flags;
                                if ((_e509 & kFlagLodNear) != 0u) {
                                    {
                                        let _e513 = v_fade_1;
                                        has_lod_dither = (_e513.x > 0.001f);
                                    }
                                } else {
                                    let _e517 = flags;
                                    if ((_e517 & kFlagLodFar) != 0u) {
                                        {
                                            let _e521 = v_fade_1;
                                            let _e525 = v_fade_1;
                                            has_lod_dither = ((_e521.y > 0.001f) || (_e525.x < 0.999f));
                                        }
                                    } else {
                                        let _e530 = flags;
                                        if ((_e530 & kFlagLodOne) != 0u) {
                                            {
                                                let _e534 = v_fade_1;
                                                has_lod_dither = (_e534.y > 0.001f);
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
            let _e538 = has_swap_dither;
            let _e539 = has_lod_dither;
            if (_e538 || _e539) {
                {
                    let _e541 = dither_threshold();
                    door = _e541;
                    let _e543 = swap;
                    if (_e543 < 1.5f) {
                        let _e546 = door;
                        let _e547 = swap;
                        local_28 = (_e546 >= _e547);
                    } else {
                        let _e549 = swap;
                        let _e552 = door;
                        let _e553 = swap;
                        local_28 = ((_e549 > 2.5f) && (_e552 < (_e553 - 3f)));
                    }
                    let _e559 = local_28;
                    if _e559 {
                        discard;
                    }
                    let _e560 = flags;
                    let _e564 = frame;
                    if (((_e560 & kFlagBillboard) != 0u) && (_e564.world_fade.y > 0f)) {
                        {
                            let _e570 = door;
                            let _e571 = v_fade_1;
                            let _e574 = door;
                            let _e575 = v_fade_1;
                            if ((_e570 >= _e571.x) || (_e574 < _e575.y)) {
                                discard;
                            }
                        }
                    } else {
                        let _e581 = flags;
                        let _e591 = frame;
                        if (((kWorldPassMode != 4i) && ((_e581 & 896u) != 0u)) && (_e591.world_fade.y > 0f)) {
                            {
                                let _e597 = v_fade_1;
                                s_6 = _e597.x;
                                let _e600 = v_fade_1;
                                e_4 = _e600.y;
                                let _e603 = flags;
                                if ((_e603 & kFlagLodNear) != 0u) {
                                    let _e607 = door;
                                    let _e608 = s_6;
                                    local_29 = (_e607 < _e608);
                                } else {
                                    let _e610 = door;
                                    let _e611 = e_4;
                                    let _e613 = flags;
                                    let _e617 = door;
                                    let _e618 = s_6;
                                    local_29 = ((_e610 < _e611) || (((_e613 & kFlagLodFar) != 0u) && (_e617 >= _e618)));
                                }
                                let _e623 = local_29;
                                if _e623 {
                                    discard;
                                }
                            }
                        }
                    }
                }
            }
            if (kWorldPassMode == 4i) {
                {
                    let _e626 = draw;
                    bb_up = _e626.up.xyz;
                    let _e630 = draw;
                    bb_sun = _e630.sun.xyz;
                    let _e634 = frame;
                    let _e637 = v_position_1;
                    bb_to_eye = (_e634.eye.xyz - _e637);
                    let _e640 = bb_to_eye;
                    bb_eye_dist = length(_e640);
                    let _e643 = bb_to_eye;
                    let _e644 = bb_eye_dist;
                    bb_view = vec3<f32>((_e643 / vec3(max(_e644, 0.0001f))));
                    let _e651 = v_normal_1;
                    let _e652 = v_normal_1;
                    if (dot(_e651, _e652) > 0.00000001f) {
                        let _e656 = v_normal_1;
                        local_30 = normalize(_e656);
                    } else {
                        let _e658 = bb_up;
                        local_30 = _e658;
                    }
                    let _e660 = local_30;
                    bb_n = _e660;
                    let _e662 = frame;
                    if (_e662.sun_color.w >= 0f) {
                        let _e667 = frame;
                        local_31 = _e667.sun_color.xyz;
                    } else {
                        local_31 = kSunColour;
                    }
                    let _e671 = local_31;
                    bb_sun_col = _e671;
                    let _e673 = frame;
                    if (_e673.sun_color.w >= 0f) {
                        let _e678 = frame;
                        local_32 = _e678.sky_color.xyz;
                    } else {
                        local_32 = kSkyColour;
                    }
                    let _e682 = local_32;
                    bb_sky_col = _e682;
                    let _e684 = frame;
                    if (_e684.sun_color.w >= 0f) {
                        let _e689 = frame;
                        local_33 = _e689.ground_color.xyz;
                    } else {
                        local_33 = kGroundColour;
                    }
                    let _e693 = local_33;
                    bb_gnd_col = _e693;
                    let _e695 = frame;
                    if (_e695.track_light_color.w > 0.5f) {
                        let _e700 = bb_sun_col;
                        let _e701 = frame;
                        bb_sun_col = (_e700 * _e701.track_light_color.xyz);
                    }
                    let _e705 = frame;
                    if (_e705.track_dark_color.w > 0.001f) {
                        {
                            let _e710 = bb_gnd_col;
                            let _e711 = frame;
                            let _e714 = frame;
                            bb_gnd_col = mix(_e710, _e711.track_dark_color.xyz, vec3(clamp(_e714.track_dark_color.w, 0f, 1f)));
                        }
                    }
                    let _e722 = frame;
                    if (_e722.sun_color.w >= 0f) {
                        let _e727 = frame;
                        local_34 = clamp(_e727.sun_color.w, 0f, 1f);
                    } else {
                        let _e733 = frame;
                        local_34 = clamp(_e733.shadow.z, 0f, 1f);
                    }
                    let _e740 = local_34;
                    bb_sh_scale = _e740;
                    let _e742 = v_colour_1;
                    bb_vc = max(_e742.xyz, vec3(0f));
                    if kMobileFast {
                        let _e748 = bb_vc;
                        let _e751 = bb_vc;
                        local_35 = (_e748 * mix(vec3(1f), sqrt(_e751), vec3(0.7f)));
                    } else {
                        let _e757 = bb_vc;
                        local_35 = pow(_e757, vec3(1.35f));
                    }
                    let _e762 = local_35;
                    bb_tint = _e762;
                    let _e764 = early_cutout_t;
                    let _e767 = bb_tint;
                    bb_albedo = (_e764.xyz * (1.85f * _e767));
                    let _e771 = bb_n;
                    let _e772 = bb_sun;
                    bb_ndl = max(dot(_e771, _e772), 0f);
                    let _e781 = frame;
                    if ((kMobileFast && !(kThreeCascades)) && (_e781.shadow.w <= 1.5f)) {
                        local_36 = 240f;
                    } else {
                        local_36 = 420f;
                    }
                    let _e790 = local_36;
                    bb_sh_lim = _e790;
                    let _e792 = bb_sh_scale;
                    let _e797 = bb_eye_dist;
                    let _e798 = bb_sh_lim;
                    if ((_e792 > 0.001f) && ((!(kMobileFast) || kThreeCascades) || (_e797 < _e798))) {
                        {
                            let _e802 = v_position_1;
                            let _e803 = bb_up;
                            let _e806 = sun_shadow(_e802, _e803, false, true);
                            bb_sv = _e806;
                            let _e810 = bb_sv;
                            bb_raw_sh = mix(0.32f, 1f, _e810);
                        }
                    }
                    let _e813 = bb_raw_sh;
                    let _e814 = bb_sh_scale;
                    bb_shade = mix(1f, _e813, _e814);
                    let _e820 = bb_up;
                    let _e821 = bb_sun;
                    let _e825 = frame;
                    bb_day_bounce = (smoothstep(-0.02f, 0.18f, dot(_e820, _e821)) * (1f - clamp(_e825.sky_color.w, 0f, 1f)));
                    let _e834 = bb_gnd_col;
                    let _e835 = bb_sky_col;
                    let _e838 = bb_n;
                    let _e839 = bb_up;
                    let _e847 = bb_day_bounce;
                    bb_hemi = (mix(_e834, _e835, vec3((0.5f + (0.5f * dot(_e838, _e839))))) * mix(1f, 1.24f, _e847));
                    let _e851 = bb_albedo;
                    let _e852 = bb_sun_col;
                    let _e855 = bb_day_bounce;
                    let _e858 = bb_ndl;
                    let _e860 = bb_shade;
                    let _e862 = bb_hemi;
                    let _e865 = draw;
                    bb_col = ((_e851 * ((((_e852 * mix(1f, 1.36f, _e855)) * _e858) * _e860) + _e862)) * _e865.up.w);
                    let _e872 = bb_up;
                    let _e873 = bb_sun;
                    bb_sss_vis = smoothstep(0.02f, 0.22f, clamp(dot(_e872, _e873), 0f, 1f));
                    let _e880 = bb_sss_vis;
                    if (_e880 > 0.001f) {
                        {
                            let _e883 = bb_view;
                            let _e884 = bb_sun;
                            bb_bsd = clamp(dot(_e883, -(_e884)), 0f, 1f);
                            if kMobileFast {
                                let _e891 = bb_bsd;
                                let _e892 = bb_bsd;
                                local_37 = (_e891 * _e892);
                            } else {
                                let _e894 = bb_bsd;
                                local_37 = pow(_e894, 1.8f);
                            }
                            let _e898 = local_37;
                            bb_bs = _e898;
                            let _e900 = bb_n;
                            let _e902 = bb_sun;
                            bb_rw = clamp(((dot(-(_e900), _e902) * 0.5f) + 0.5f), 0f, 1f);
                            let _e912 = bb_col;
                            let _e913 = bb_albedo;
                            let _e918 = frame;
                            let _e923 = bb_sun_col;
                            let _e925 = bb_bs;
                            let _e928 = bb_rw;
                            let _e935 = bb_shade;
                            let _e939 = bb_sss_vis;
                            let _e942 = draw;
                            bb_col = (_e912 + ((((((_e913 * (vec3<f32>(1.26f, 1.08f, 0.74f) * _e918.mat_foliage_water.xyz)) * _e923) * ((_e925 * 0.62f) + (_e928 * 0.38f))) * mix(0.5f, 1f, _e935)) * (0.66f * _e939)) * _e942.up.w));
                        }
                    }
                    let _e947 = bb_col;
                    let _e948 = bb_eye_dist;
                    let _e949 = bb_view;
                    let _e951 = bb_up;
                    let _e952 = bb_sun;
                    let _e953 = apply_haze_dir(_e947, _e948, -(_e949), _e951, _e952);
                    bb_col = _e953;
                    let _e954 = bb_col;
                    let _e955 = out_rgb(_e954);
                    let _e956 = early_a2c_alpha;
                    out_color = vec4<f32>(_e955.x, _e955.y, _e955.z, _e956);
                    return;
                }
            } else {
                if (kMobileFast && (kWorldPassMode == 2i)) {
                    {
                        let _e964 = draw;
                        cov_up = _e964.up.xyz;
                        let _e968 = draw;
                        cov_sun = _e968.sun.xyz;
                        let _e972 = frame;
                        let _e975 = v_position_1;
                        cov_to_eye = (_e972.eye.xyz - _e975);
                        let _e978 = cov_to_eye;
                        cov_eye_dist = length(_e978);
                        let _e981 = cov_to_eye;
                        let _e982 = cov_eye_dist;
                        cov_view = vec3<f32>((_e981 / vec3(max(_e982, 0.0001f))));
                        let _e989 = v_normal_1;
                        let _e990 = v_normal_1;
                        if (dot(_e989, _e990) > 0.00000001f) {
                            let _e994 = v_normal_1;
                            local_38 = normalize(_e994);
                        } else {
                            let _e996 = cov_up;
                            local_38 = _e996;
                        }
                        let _e998 = local_38;
                        cov_n = _e998;
                        let _e1000 = cov_n;
                        let _e1001 = cov_view;
                        if (dot(_e1000, _e1001) < 0f) {
                            let _e1005 = cov_n;
                            cov_n = -(_e1005);
                        }
                        let _e1007 = have_early_cutout;
                        if _e1007 {
                            let _e1008 = early_cutout_t;
                            local_40 = _e1008;
                        } else {
                            let _e1009 = flags;
                            if ((_e1009 & kFlagTextured) != 0u) {
                                let _e1013 = v_uv0_1;
                                let _e1014 = draw;
                                let _e1018 = textureSample(albedo_tex, albedo_smp, (_e1013 * _e1014.tint.xy));
                                local_39 = _e1018;
                            } else {
                                let _e1019 = draw;
                                let _e1021 = _e1019.tint.xyz;
                                local_39 = vec4<f32>(_e1021.x, _e1021.y, _e1021.z, 1f);
                            }
                            let _e1028 = local_39;
                            local_40 = _e1028;
                        }
                        let _e1030 = local_40;
                        cov_t = _e1030;
                        let _e1032 = flags;
                        if ((_e1032 & kFlagVertexLit) != 0u) {
                            {
                                let _e1036 = v_colour_1;
                                cvc = max(_e1036.xyz, vec3(0f));
                                let _e1042 = cov_t;
                                let _e1044 = cov_t;
                                let _e1046 = cvc;
                                let _e1047 = cvc;
                                let _e1049 = (_e1044.xyz * (_e1046 * _e1047));
                                cov_t.x = _e1049.x;
                                cov_t.y = _e1049.y;
                                cov_t.z = _e1049.z;
                            }
                        }
                        let _e1056 = flags;
                        if ((_e1056 & kFlagAoMap) != 0u) {
                            let _e1062 = v_uv2_1;
                            let _e1063 = textureSample(ao_map_tex, ao_map_smp, _e1062);
                            local_41 = (0.05f + (0.95f * _e1063.y));
                        } else {
                            local_41 = 1f;
                        }
                        let _e1069 = local_41;
                        cov_ao = _e1069;
                        let _e1071 = frame;
                        if (_e1071.sun_color.w >= 0f) {
                            let _e1076 = frame;
                            local_42 = _e1076.sun_color.xyz;
                        } else {
                            local_42 = kSunColour;
                        }
                        let _e1080 = local_42;
                        cov_sun_col = _e1080;
                        let _e1082 = frame;
                        if (_e1082.sun_color.w >= 0f) {
                            let _e1087 = frame;
                            local_43 = _e1087.sky_color.xyz;
                        } else {
                            local_43 = kSkyColour;
                        }
                        let _e1091 = local_43;
                        cov_sky_col = _e1091;
                        let _e1093 = frame;
                        if (_e1093.sun_color.w >= 0f) {
                            let _e1098 = frame;
                            local_44 = _e1098.ground_color.xyz;
                        } else {
                            local_44 = kGroundColour;
                        }
                        let _e1102 = local_44;
                        cov_gnd_col = _e1102;
                        let _e1104 = frame;
                        if (_e1104.track_light_color.w > 0.5f) {
                            let _e1109 = cov_sun_col;
                            let _e1110 = frame;
                            cov_sun_col = (_e1109 * _e1110.track_light_color.xyz);
                        }
                        let _e1114 = frame;
                        if (_e1114.track_dark_color.w > 0.001f) {
                            {
                                let _e1119 = cov_gnd_col;
                                let _e1120 = frame;
                                let _e1123 = frame;
                                cov_gnd_col = mix(_e1119, _e1120.track_dark_color.xyz, vec3(clamp(_e1123.track_dark_color.w, 0f, 1f)));
                            }
                        }
                        let _e1131 = frame;
                        if (_e1131.sun_color.w >= 0f) {
                            let _e1136 = frame;
                            local_45 = clamp(_e1136.sun_color.w, 0f, 1f);
                        } else {
                            let _e1142 = frame;
                            local_45 = clamp(_e1142.shadow.z, 0f, 1f);
                        }
                        let _e1149 = local_45;
                        cov_sh_scale = _e1149;
                        let _e1151 = cov_n;
                        let _e1152 = cov_sun;
                        cov_ndl = max(dot(_e1151, _e1152), 0f);
                        let _e1160 = frame;
                        if (!(kThreeCascades) && (_e1160.shadow.w <= 1.5f)) {
                            local_46 = 240f;
                        } else {
                            local_46 = 420f;
                        }
                        let _e1169 = local_46;
                        cov_sh_lim = _e1169;
                        let _e1171 = cov_sh_scale;
                        let _e1174 = cov_ndl;
                        let _e1178 = cov_eye_dist;
                        let _e1179 = cov_sh_lim;
                        if (((_e1171 > 0.001f) && (_e1174 > 0f)) && (kThreeCascades || (_e1178 < _e1179))) {
                            {
                                let _e1183 = v_position_1;
                                let _e1184 = cov_n;
                                let _e1187 = sun_shadow(_e1183, _e1184, false, true);
                                cov_raw_sh = _e1187;
                            }
                        }
                        let _e1189 = cov_raw_sh;
                        let _e1190 = cov_sh_scale;
                        cov_shade = mix(1f, _e1189, _e1190);
                        let _e1193 = flags;
                        cov_is_prop = ((_e1193 & 896u) != 0u);
                        let _e1206 = cov_up;
                        let _e1207 = cov_sun;
                        let _e1211 = frame;
                        cov_day_bounce = (smoothstep(-0.02f, 0.18f, dot(_e1206, _e1207)) * (1f - clamp(_e1211.sky_color.w, 0f, 1f)));
                        let _e1220 = cov_is_prop;
                        if _e1220 {
                            let _e1222 = cov_sky_col;
                            let _e1225 = cov_gnd_col;
                            local_47 = ((0.7f * _e1222) + (0.3f * _e1225));
                        } else {
                            let _e1228 = cov_gnd_col;
                            let _e1229 = cov_sky_col;
                            let _e1232 = cov_n;
                            let _e1233 = cov_up;
                            local_47 = mix(_e1228, _e1229, vec3((0.5f + (0.5f * dot(_e1232, _e1233)))));
                        }
                        let _e1240 = local_47;
                        let _e1243 = cov_day_bounce;
                        cov_hemi = (_e1240 * mix(1f, 1.24f, _e1243));
                        let _e1247 = cov_t;
                        let _e1249 = cov_sun_col;
                        let _e1252 = cov_day_bounce;
                        let _e1255 = cov_ndl;
                        let _e1257 = cov_shade;
                        let _e1259 = cov_hemi;
                        let _e1261 = cov_ao;
                        let _e1264 = draw;
                        cov_col = ((_e1247.xyz * (((((_e1249 * mix(1f, 1.36f, _e1252)) * _e1255) * _e1257) + _e1259) * _e1261)) * _e1264.up.w);
                        let _e1269 = flags;
                        if ((_e1269 & 393216u) == 393216u) {
                            {
                                let _e1280 = cov_up;
                                let _e1281 = cov_sun;
                                cov_sss_vis = smoothstep(0.02f, 0.22f, clamp(dot(_e1280, _e1281), 0f, 1f));
                                let _e1288 = cov_sss_vis;
                                if (_e1288 > 0.001f) {
                                    {
                                        let _e1291 = cov_view;
                                        let _e1292 = cov_sun;
                                        cbsd = clamp(dot(_e1291, -(_e1292)), 0f, 1f);
                                        let _e1299 = cbsd;
                                        let _e1300 = cbsd;
                                        cbs = (_e1299 * _e1300);
                                        let _e1303 = cov_n;
                                        let _e1305 = cov_sun;
                                        crw = clamp(((dot(-(_e1303), _e1305) * 0.5f) + 0.5f), 0f, 1f);
                                        let _e1315 = cov_col;
                                        let _e1316 = cov_t;
                                        let _e1322 = frame;
                                        let _e1327 = cov_sun_col;
                                        let _e1329 = cbs;
                                        let _e1332 = crw;
                                        let _e1339 = cov_shade;
                                        let _e1343 = cov_sss_vis;
                                        let _e1346 = cov_ao;
                                        let _e1348 = draw;
                                        cov_col = (_e1315 + (((((((_e1316.xyz * (vec3<f32>(1.26f, 1.08f, 0.74f) * _e1322.mat_foliage_water.xyz)) * _e1327) * ((_e1329 * 0.62f) + (_e1332 * 0.38f))) * mix(0.5f, 1f, _e1339)) * (0.72f * _e1343)) * _e1346) * _e1348.up.w));
                                    }
                                }
                            }
                        }
                        let _e1356 = cov_eye_dist;
                        if ((!(kEnvProbe) && !(kWorldDayOnly)) && (_e1356 < 42f)) {
                            {
                                let _e1360 = headlights;
                                chl_count = min(i32((_e1360.count_night.x + 0.5f)), 2i);
                                let _e1369 = headlights;
                                chl_night = _e1369.count_night.y;
                                let _e1373 = chl_count;
                                let _e1376 = chl_night;
                                if ((_e1373 > 0i) && (_e1376 > 0.02f)) {
                                    {
                                        loop {
                                            let _e1385 = i_4;
                                            let _e1386 = chl_count;
                                            if !((_e1385 < _e1386)) {
                                                break;
                                            }
                                            {
                                                let _e1392 = i_4;
                                                let _e1395 = headlights.beams[_e1392];
                                                origin = _e1395.origin_range.xyz;
                                                let _e1399 = i_4;
                                                let _e1402 = headlights.beams[_e1399];
                                                range = _e1402.origin_range.w;
                                                let _e1406 = v_position_1;
                                                let _e1407 = origin;
                                                to_p = (_e1406 - _e1407);
                                                let _e1410 = to_p;
                                                let _e1411 = to_p;
                                                d2_ = dot(_e1410, _e1411);
                                                let _e1414 = d2_;
                                                let _e1415 = range;
                                                let _e1416 = range;
                                                let _e1419 = d2_;
                                                if ((_e1414 >= (_e1415 * _e1416)) || (_e1419 < 0.04f)) {
                                                    continue;
                                                }
                                                let _e1423 = to_p;
                                                let _e1424 = i_4;
                                                let _e1427 = headlights.beams[_e1424];
                                                if (dot(_e1423, _e1427.dir_power.xyz) <= 0.15f) {
                                                    continue;
                                                }
                                                let _e1433 = i_4;
                                                let _e1436 = headlights.beams[_e1433];
                                                let _e1438 = v_position_1;
                                                c_11 = (_e1436.proj * vec4<f32>(_e1438.x, _e1438.y, _e1438.z, 1f));
                                                let _e1446 = c_11;
                                                if (_e1446.w <= 0.05f) {
                                                    continue;
                                                }
                                                let _e1450 = c_11;
                                                let _e1452 = c_11;
                                                buv = (((_e1450.xy / vec2(_e1452.w)) * 0.5f) + vec2(0.5f));
                                                let _e1462 = buv;
                                                let _e1466 = buv;
                                                let _e1471 = buv;
                                                let _e1476 = buv;
                                                if ((((_e1462.x <= 0f) || (_e1466.x >= 1f)) || (_e1471.y <= 0f)) || (_e1476.y >= 1f)) {
                                                    continue;
                                                }
                                                let _e1481 = buv;
                                                let _e1482 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e1481);
                                                ck = _e1482;
                                                let _e1484 = ck;
                                                let _e1486 = ck;
                                                let _e1489 = ck;
                                                let _e1492 = ck;
                                                pat = (max(max(_e1484.x, _e1486.y), _e1489.z) * max(_e1492.w, 0.25f));
                                                let _e1498 = d2_;
                                                dist = sqrt(_e1498);
                                                let _e1502 = dist;
                                                let _e1503 = range;
                                                att_u = clamp(f32((1f - (_e1502 / _e1503))), 0f, 1f);
                                                let _e1511 = att_u;
                                                let _e1512 = att_u;
                                                att = (_e1511 * sqrt(_e1512));
                                                let _e1518 = buv;
                                                let _e1525 = buv;
                                                let _e1533 = buv;
                                                let _e1541 = buv;
                                                edge = (((smoothstep(0f, 0.22f, f32(_e1518.x)) * (1f - smoothstep(0.78f, 1f, f32(_e1525.x)))) * smoothstep(0f, 0.16f, f32(_e1533.y))) * (1f - smoothstep(0.84f, 1f, f32(_e1541.y))));
                                                let _e1548 = cov_n;
                                                let _e1549 = to_p;
                                                let _e1551 = dist;
                                                nl_hl = dot(_e1548, vec3<f32>((-(_e1549) / vec3(_e1551))));
                                                let _e1560 = nl_hl;
                                                let _e1564 = nl_hl;
                                                facing = (smoothstep(-0.05f, 0.04f, _e1560) * mix(0.28f, 1f, clamp(_e1564, 0f, 1f)));
                                                let _e1571 = chl_sum;
                                                let _e1572 = i_4;
                                                let _e1575 = headlights.beams[_e1572];
                                                let _e1583 = pat;
                                                let _e1585 = att;
                                                let _e1587 = edge;
                                                let _e1589 = facing;
                                                let _e1591 = i_4;
                                                let _e1594 = headlights.beams[_e1591];
                                                chl_sum = (_e1571 + ((((((_e1575.color.xyz * vec3<f32>(1f, 0.97f, 0.9f)) * _e1583) * _e1585) * _e1587) * _e1589) * _e1594.dir_power.w));
                                            }
                                            continuing {
                                                let _e1389 = i_4;
                                                i_4 = (_e1389 + 1i);
                                            }
                                        }
                                        let _e1599 = chl_sum;
                                        let _e1602 = chl_sum;
                                        chl_sum = (_e1599 / (vec3(1f) + (_e1602 * 0.22f)));
                                        let _e1607 = cov_col;
                                        let _e1608 = cov_t;
                                        let _e1610 = chl_sum;
                                        let _e1612 = chl_night;
                                        let _e1614 = draw;
                                        cov_col = (_e1607 + (((_e1608.xyz * _e1610) * _e1612) * _e1614.up.w));
                                    }
                                }
                            }
                        }
                        let _e1619 = flags;
                        if ((_e1619 & kFlagEmissiveMap) != 0u) {
                            {
                                let _e1623 = draw;
                                let _e1626 = draw;
                                em_f = clamp(((_e1623.params.z - floor((_e1626.params.z + 0.01f))) / 0.45f), 0f, 1f);
                                let _e1639 = v_emissive_thresh_1;
                                let _e1642 = v_emissive_thresh_1;
                                let _e1645 = frame;
                                let _e1649 = em_f;
                                em_g = max(smoothstep((_e1639 - 0.04f), (_e1642 + 0.04f), _e1645.sky_color.w), _e1649);
                                let _e1652 = em_g;
                                if (_e1652 > 0.002f) {
                                    {
                                        let _e1655 = v_uv0_1;
                                        let _e1656 = draw;
                                        em_uv = (_e1655 * _e1656.tint.xy);
                                        let _e1661 = flags;
                                        if ((_e1661 & kFlagLightMap) != 0u) {
                                            let _e1665 = em_uv;
                                            let _e1666 = textureSample(layer_c_tex, layer_c_smp, _e1665);
                                            local_48 = _e1666.xyz;
                                        } else {
                                            let _e1668 = em_uv;
                                            let _e1669 = textureSample(light_map_tex, light_map_smp, _e1668);
                                            local_48 = _e1669.xyz;
                                        }
                                        let _e1672 = local_48;
                                        em = _e1672;
                                        let _e1674 = cov_col;
                                        let _e1675 = em;
                                        let _e1676 = em_g;
                                        let _e1679 = frame;
                                        let _e1684 = draw;
                                        cov_col = (_e1674 + (((_e1675 * _e1676) * (1.6f * _e1679.mat_water_shallow.w)) * _e1684.up.w));
                                    }
                                }
                            }
                        }
                        let _e1689 = cov_col;
                        let _e1690 = cov_eye_dist;
                        let _e1691 = cov_view;
                        let _e1693 = cov_up;
                        let _e1694 = cov_sun;
                        let _e1695 = apply_haze_dir(_e1689, _e1690, -(_e1691), _e1693, _e1694);
                        cov_col = _e1695;
                        let _e1696 = cov_col;
                        let _e1697 = out_rgb(_e1696);
                        let _e1698 = early_a2c_alpha;
                        out_color = vec4<f32>(_e1697.x, _e1697.y, _e1697.z, _e1698);
                        return;
                    }
                } else {
                    {
                        let _e1705 = flags;
                        if ((kWorldPassMode != 2i) && ((_e1705 & kFlagUnlitVertexColor) != 0u)) {
                            {
                                let _e1710 = flags;
                                if ((_e1710 & kFlagTextured) != 0u) {
                                    {
                                        let _e1714 = draw;
                                        up_led = normalize(_e1714.up.xyz);
                                        let _e1719 = draw;
                                        sun_led = normalize(_e1719.sun.xyz);
                                        let _e1724 = frame;
                                        t_led = max(_e1724.env_basis_x.w, 0f);
                                        let _e1730 = draw;
                                        mask_rep = clamp(_e1730.tint.z, 4f, 128f);
                                        let _e1737 = v_uv0_1;
                                        anim_uv = _e1737;
                                        let _e1741 = draw;
                                        if (_e1741.tint.w < 1.5f) {
                                            {
                                                let _e1750 = t_led;
                                                if (_e1750 < 1.5f) {
                                                    {
                                                        row_idx = 0i;
                                                        let _e1756 = t_led;
                                                        beat = (1f + (0.3f * exp((-(fract((_e1756 / 1.5f))) * 4f))));
                                                    }
                                                } else {
                                                    let _e1766 = t_led;
                                                    if (_e1766 < 3f) {
                                                        {
                                                            row_idx = 1i;
                                                            let _e1772 = t_led;
                                                            beat = (1f + (0.3f * exp((-(fract(((_e1772 - 1.5f) / 1.5f))) * 4f))));
                                                        }
                                                    } else {
                                                        let _e1784 = t_led;
                                                        if (_e1784 < 4f) {
                                                            {
                                                                row_idx = 2i;
                                                                let _e1790 = t_led;
                                                                beat = (1.05f + (0.38f * exp((-(fract(_e1790)) * 4.5f))));
                                                            }
                                                        } else {
                                                            let _e1798 = t_led;
                                                            if (_e1798 < 5f) {
                                                                {
                                                                    row_idx = 3i;
                                                                    let _e1804 = t_led;
                                                                    beat = (1.1f + (0.42f * exp((-(fract(_e1804)) * 4.5f))));
                                                                }
                                                            } else {
                                                                let _e1812 = t_led;
                                                                if (_e1812 < 6f) {
                                                                    {
                                                                        row_idx = 4i;
                                                                        let _e1818 = t_led;
                                                                        beat = (1.15f + (0.48f * exp((-(fract(_e1818)) * 4.5f))));
                                                                    }
                                                                } else {
                                                                    let _e1826 = t_led;
                                                                    if (_e1826 < 10.5f) {
                                                                        {
                                                                            let _e1830 = t_led;
                                                                            row_idx = (5i + i32(floor((fract((_e1830 * 2.5f)) * 2f))));
                                                                            let _e1841 = t_led;
                                                                            beat = (1.25f + (0.3f * sin((_e1841 * 15.707963f))));
                                                                        }
                                                                    } else {
                                                                        {
                                                                            row_idx = 7i;
                                                                            let _e1850 = t_led;
                                                                            beat = (0.95f + (0.08f * sin((_e1850 * 2.2f))));
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e1856 = v_uv0_1;
                                                let _e1858 = v_uv0_1;
                                                let _e1860 = row_idx;
                                                anim_uv = vec2<f32>(_e1856.x, fract((_e1858.y + (f32(_e1860) * 0.125f))));
                                                let _e1868 = beat;
                                                emissive_boost = (1.55f * _e1868);
                                            }
                                        } else {
                                            {
                                                let _e1870 = t_led;
                                                let _e1873 = floor((_e1870 * 0.75f));
                                                frame_idx = i32((_e1873 - (floor((_e1873 / 16f)) * 16f)));
                                                let _e1881 = frame_idx;
                                                col_i = (_e1881 % 8i);
                                                let _e1885 = frame_idx;
                                                row_i = (_e1885 / 8i);
                                                let _e1889 = v_uv0_1;
                                                let _e1891 = col_i;
                                                let _e1897 = v_uv0_1;
                                                let _e1899 = row_i;
                                                anim_uv = vec2<f32>(fract((_e1889.x + (f32(_e1891) * 0.125f))), fract((_e1897.y + (f32(_e1899) * 0.5f))));
                                                emissive_boost = 1.3f;
                                            }
                                        }
                                        let _e1907 = anim_uv;
                                        let _e1908 = textureSample(albedo_tex, albedo_smp, _e1907);
                                        led_rgb = _e1908.xyz;
                                        let _e1911 = flags;
                                        if ((_e1911 & kFlagVertexBlend) != 0u) {
                                            {
                                                let _e1915 = v_uv0_1;
                                                let _e1916 = mask_rep;
                                                let _e1918 = textureSample(layer_b_tex, layer_b_smp, (_e1915 * _e1916));
                                                mask_rgb = _e1918.xyz;
                                                let _e1921 = mask_rgb;
                                                mask_luma = clamp(dot(_e1921, vec3(0.3333f)), 0f, 1f);
                                                let _e1929 = led_rgb;
                                                let _e1932 = mask_luma;
                                                led_rgb = (_e1929 * mix(0.62f, 1.18f, _e1932));
                                            }
                                        }
                                        let _e1935 = led_rgb;
                                        let _e1936 = emissive_boost;
                                        let _e1938 = draw;
                                        led_col = ((_e1935 * _e1936) * _e1938.up.w);
                                        let _e1943 = led_col;
                                        let _e1944 = v_position_1;
                                        let _e1945 = up_led;
                                        let _e1946 = sun_led;
                                        let _e1947 = apply_haze(_e1943, _e1944, _e1945, _e1946);
                                        led_col = _e1947;
                                        let _e1948 = led_col;
                                        let _e1949 = out_rgb(_e1948);
                                        if kLinearOut {
                                            local_49 = 0f;
                                        } else {
                                            local_49 = 1f;
                                        }
                                        let _e1953 = local_49;
                                        out_color = vec4<f32>(_e1949.x, _e1949.y, _e1949.z, _e1953);
                                        return;
                                    }
                                } else {
                                    let _e1958 = draw;
                                    if (_e1958.params.w > 1.5f) {
                                        {
                                            let _e1963 = v_colour_1;
                                            t_lo = clamp(((_e1963.x - 0.17255f) / 0.58039f), 0f, 1f);
                                            let _e1977 = t_lo;
                                            g_expected = (0.57647f + (0.06667f * _e1977));
                                            let _e1981 = g_expected;
                                            let _e1982 = v_colour_1;
                                            t_hi = clamp(((_e1981 - _e1982.y) / 0.4902f), 0f, 1f);
                                            let _e1994 = t_lo;
                                            let _e1995 = t_hi;
                                            u_heat = (0.5f * (_e1994 + _e1995));
                                            let _e2019 = srgb_green;
                                            let _e2020 = srgb_yellow;
                                            let _e2023 = u_heat;
                                            srgb_col = mix(_e2019, _e2020, vec3(smoothstep(0f, 0.48f, _e2023)));
                                            let _e2028 = srgb_col;
                                            let _e2029 = srgb_orange;
                                            let _e2032 = u_heat;
                                            srgb_col = mix(_e2028, _e2029, vec3(smoothstep(0.46f, 0.76f, _e2032)));
                                            let _e2036 = srgb_col;
                                            let _e2037 = srgb_red;
                                            let _e2040 = u_heat;
                                            srgb_col = mix(_e2036, _e2037, vec3(smoothstep(0.72f, 1f, _e2040)));
                                            let _e2048 = v_uv0_1;
                                            au = abs(_e2048.x);
                                            let _e2052 = v_uv0_1;
                                            let _e2054 = au;
                                            let _e2055 = kChevronSweep;
                                            chev_s = (_e2052.y + (_e2054 * _e2055));
                                            let _e2059 = chev_s;
                                            let _e2060 = kChevronPitch;
                                            cell_u = (_e2059 / _e2060);
                                            let _e2063 = cell_u;
                                            phase = f32(fract(_e2063));
                                            let _e2067 = cell_u;
                                            let _e2068 = fwidth(_e2067);
                                            aa_s = max(_e2068, 0.012f);
                                            let _e2072 = v_uv0_1;
                                            let _e2074 = fwidth(_e2072.x);
                                            aa_u = f32(max(_e2074, 0.014f));
                                            let _e2081 = aa_u;
                                            let _e2084 = aa_u;
                                            let _e2086 = au;
                                            lat_ribbon = (1f - smoothstep((0.6f - _e2081), (0.96f + _e2084), _e2086));
                                            let _e2093 = au;
                                            spine_soft = (1f - smoothstep(0f, 0.72f, _e2093));
                                            let _e2098 = aa_u;
                                            let _e2101 = au;
                                            let _e2106 = aa_u;
                                            let _e2108 = au;
                                            edge_frame = (smoothstep((0.76f - _e2098), 0.88f, _e2101) * (1f - smoothstep(0.9f, (0.98f + _e2106), _e2108)));
                                            let _e2113 = au;
                                            wing_taper = (_e2113 * 0.055f);
                                            let _e2118 = wing_taper;
                                            let _e2120 = aa_s;
                                            let _e2125 = wing_taper;
                                            let _e2127 = aa_s;
                                            let _e2131 = phase;
                                            back_edge = smoothstep(((0.46f + _e2118) - (_e2120 * 0.85f)), ((0.51f + _e2125) + (_e2127 * 0.85f)), _e2131);
                                            let _e2136 = aa_s;
                                            let _e2141 = aa_s;
                                            let _e2145 = phase;
                                            front_edge = (1f - smoothstep((0.84f - (_e2136 * 0.85f)), (0.89f + (_e2141 * 0.85f)), _e2145));
                                            let _e2149 = back_edge;
                                            let _e2150 = front_edge;
                                            chev_raw = (_e2149 * _e2150);
                                            let _e2155 = aa_s;
                                            far_filter = smoothstep(0.18f, 0.48f, _e2155);
                                            let _e2158 = chev_raw;
                                            let _e2160 = far_filter;
                                            chev_mask = mix(_e2158, 0.38f, _e2160);
                                            let _e2165 = aa_u;
                                            let _e2168 = aa_u;
                                            let _e2170 = au;
                                            chev_lat = (1f - smoothstep((0.74f - _e2165), (0.94f + _e2168), _e2170));
                                            let _e2174 = chev_mask;
                                            let _e2175 = chev_lat;
                                            chev = (_e2174 * _e2175);
                                            let _e2180 = phase;
                                            let _e2182 = front_edge;
                                            let _e2185 = far_filter;
                                            let _e2188 = chev_lat;
                                            lead_rim = (((smoothstep(0.68f, 0.85f, _e2180) * _e2182) * (1f - _e2185)) * _e2188);
                                            let _e2191 = lead_rim;
                                            let _e2194 = chev;
                                            let _e2198 = spine_soft;
                                            highlight = clamp((((_e2191 * 0.42f) + (_e2194 * 0.18f)) + (_e2198 * 0.1f)), 0f, 0.55f);
                                            let _e2206 = srgb_col;
                                            let _e2207 = srgb_col;
                                            let _e2216 = highlight;
                                            srgb_lit = mix(_e2206, min((_e2207 + vec3<f32>(0.18f, 0.18f, 0.16f)), vec3(1f)), vec3(_e2216));
                                            let _e2220 = srgb_lit;
                                            let _e2223 = edge_frame;
                                            srgb_lit = (_e2220 * (1f - (0.35f * _e2223)));
                                            let _e2227 = srgb_lit;
                                            lin_col = pow(max(_e2227, vec3(0f)), vec3(2.2f));
                                            let _e2235 = frame;
                                            night_k = clamp(_e2235.sky_color.w, 0f, 1f);
                                            let _e2244 = night_k;
                                            tod_gain = mix(2.15f, 0.92f, _e2244);
                                            let _e2251 = u_heat;
                                            brake_presence = mix(1f, 1.18f, smoothstep(0.45f, 0.9f, _e2251));
                                            let _e2255 = lat_ribbon;
                                            let _e2258 = spine_soft;
                                            let _e2262 = edge_frame;
                                            ribbon_a = ((_e2255 * (0.34f + (0.12f * _e2258))) + (_e2262 * 0.22f));
                                            let _e2267 = chev;
                                            chev_a = (_e2267 * 0.56f);
                                            let _e2271 = ribbon_a;
                                            let _e2272 = chev_a;
                                            let _e2274 = brake_presence;
                                            shape_a = clamp(((_e2271 + _e2272) * _e2274), 0f, 0.9f);
                                            let _e2280 = shape_a;
                                            let _e2281 = v_colour_1;
                                            a_3 = (_e2280 * _e2281.w);
                                            let _e2285 = a_3;
                                            if (_e2285 > 0.004f) {
                                                let _e2288 = lin_col;
                                                let _e2289 = draw;
                                                let _e2293 = tod_gain;
                                                let _e2295 = out_rgb(((_e2288 * _e2289.up.w) * _e2293));
                                                local_50 = _e2295;
                                            } else {
                                                local_50 = vec3(0f);
                                            }
                                            let _e2299 = local_50;
                                            encoded = _e2299;
                                            let _e2301 = encoded;
                                            let _e2302 = a_3;
                                            let _e2303 = (_e2301 * _e2302);
                                            let _e2304 = a_3;
                                            out_color = vec4<f32>(_e2303.x, _e2303.y, _e2303.z, _e2304);
                                            return;
                                        }
                                    } else {
                                        {
                                            let _e2309 = v_colour_1;
                                            c_12 = pow(_e2309.xyz, vec3(2.2f));
                                            let _e2315 = c_12;
                                            let _e2316 = draw;
                                            let _e2320 = out_rgb((_e2315 * _e2316.up.w));
                                            encoded_1 = _e2320;
                                            let _e2322 = v_colour_1;
                                            a_4 = _e2322.w;
                                            let _e2325 = encoded_1;
                                            let _e2326 = a_4;
                                            let _e2327 = (_e2325 * _e2326);
                                            let _e2328 = a_4;
                                            out_color = vec4<f32>(_e2327.x, _e2327.y, _e2327.z, _e2328);
                                            return;
                                        }
                                    }
                                }
                            }
                        } else {
                            {
                                let _e2333 = draw;
                                up_10 = normalize(_e2333.up.xyz);
                                let _e2338 = draw;
                                sun_8 = normalize(_e2338.sun.xyz);
                                let _e2343 = frame;
                                let _e2346 = v_position_1;
                                to_eye = (_e2343.eye.xyz - _e2346);
                                let _e2349 = to_eye;
                                eye_dist = length(_e2349);
                                let _e2352 = to_eye;
                                let _e2353 = eye_dist;
                                view = vec3<f32>((_e2352 / vec3(max(_e2353, 0.0001f))));
                                let _e2361 = v_normal_1;
                                let _e2362 = v_normal_1;
                                if (dot(_e2361, _e2362) > 0.00000001f) {
                                    {
                                        let _e2366 = v_normal_1;
                                        n_geom = normalize(_e2366);
                                    }
                                } else {
                                    {
                                        let _e2368 = dp1_quad;
                                        let _e2369 = dp2_quad;
                                        fn_ = cross(_e2368, _e2369);
                                        let _e2372 = fn_;
                                        let _e2373 = fn_;
                                        if (dot(_e2372, _e2373) > 0.0000000001f) {
                                            let _e2377 = fn_;
                                            local_51 = vec3<f32>(normalize(_e2377));
                                        } else {
                                            let _e2380 = up_10;
                                            local_51 = _e2380;
                                        }
                                        let _e2382 = local_51;
                                        n_geom = _e2382;
                                    }
                                }
                                let _e2383 = blend_2;
                                let _e2385 = flags;
                                let _e2390 = flags;
                                let _e2395 = n_geom;
                                let _e2396 = view;
                                if ((((_e2383 == kCoverage) || ((_e2385 & kFlagAnimFlag) != 0u)) && ((_e2390 & kFlagBillboard) == 0u)) && (dot(_e2395, _e2396) < 0f)) {
                                    {
                                        let _e2401 = n_geom;
                                        n_geom = -(_e2401);
                                    }
                                }
                                let _e2403 = frame;
                                if (_e2403.sun_color.w >= 0f) {
                                    let _e2408 = frame;
                                    local_52 = _e2408.sun_color.xyz;
                                } else {
                                    local_52 = kSunColour;
                                }
                                let _e2412 = local_52;
                                sun_col = _e2412;
                                let _e2414 = frame;
                                if (_e2414.sun_color.w >= 0f) {
                                    let _e2419 = frame;
                                    local_53 = _e2419.sky_color.xyz;
                                } else {
                                    local_53 = kSkyColour;
                                }
                                let _e2423 = local_53;
                                sky_col = _e2423;
                                let _e2425 = frame;
                                if (_e2425.sun_color.w >= 0f) {
                                    let _e2430 = frame;
                                    local_54 = _e2430.ground_color.xyz;
                                } else {
                                    local_54 = kGroundColour;
                                }
                                let _e2434 = local_54;
                                gnd_col = _e2434;
                                let _e2436 = frame;
                                if (_e2436.track_light_color.w > 0.5f) {
                                    let _e2441 = sun_col;
                                    let _e2442 = frame;
                                    sun_col = (_e2441 * _e2442.track_light_color.xyz);
                                }
                                let _e2446 = frame;
                                if (_e2446.track_dark_color.w > 0.001f) {
                                    {
                                        let _e2451 = gnd_col;
                                        let _e2452 = frame;
                                        let _e2455 = frame;
                                        gnd_col = mix(_e2451, _e2452.track_dark_color.xyz, vec3(clamp(_e2455.track_dark_color.w, 0f, 1f)));
                                    }
                                }
                                let _e2463 = frame;
                                if (_e2463.sun_color.w >= 0f) {
                                    let _e2468 = frame;
                                    local_55 = clamp(_e2468.sun_color.w, 0f, 1f);
                                } else {
                                    let _e2474 = frame;
                                    local_55 = clamp(_e2474.shadow.z, 0f, 1f);
                                }
                                let _e2481 = local_55;
                                shadow_scale = _e2481;
                                let _e2485 = flags;
                                if ((kWorldPassMode == 3i) && ((_e2485 & kFlagWater) != 0u)) {
                                    {
                                        let _e2490 = frame;
                                        t_sec = _e2490.env_basis_x.w;
                                        let _e2494 = v_uv2_1;
                                        wp = _e2494;
                                        let _e2496 = frame;
                                        t_x = normalize(_e2496.env_basis_x.xyz);
                                        let _e2501 = frame;
                                        t_z = normalize(_e2501.env_basis_z.xyz);
                                        let _e2506 = t_x;
                                        let _e2507 = n_geom;
                                        let _e2508 = t_x;
                                        let _e2509 = n_geom;
                                        t_proj = (_e2506 - (_e2507 * dot(_e2508, _e2509)));
                                        let _e2514 = t_proj;
                                        let _e2515 = t_proj;
                                        if (dot(_e2514, _e2515) > 0.0001f) {
                                            let _e2519 = t_proj;
                                            local_56 = normalize(_e2519);
                                        } else {
                                            let _e2521 = t_z;
                                            local_56 = _e2521;
                                        }
                                        let _e2523 = local_56;
                                        t_hat = _e2523;
                                        let _e2525 = n_geom;
                                        let _e2526 = t_hat;
                                        b_hat = normalize(cross(_e2525, _e2526));
                                        let _e2530 = uv0_dx_quad;
                                        let _e2532 = uv0_dy_quad;
                                        has_authored_flow_uv = ((length(_e2530) + length(_e2532)) > 0.00001f);
                                        let _e2538 = n_geom;
                                        nw = _e2538;
                                        let _e2540 = flags;
                                        if ((_e2540 & kFlagNormalMap) != 0u) {
                                            {
                                                let _e2546 = has_authored_flow_uv;
                                                if _e2546 {
                                                    {
                                                        let _e2547 = v_uv0_1;
                                                        let _e2550 = t_sec;
                                                        wuv_a = ((_e2547 * 50f) + (_e2550 * vec2<f32>(0.1f, 0.01f)));
                                                        let _e2556 = v_uv0_1;
                                                        let _e2559 = t_sec;
                                                        wuv_b = ((_e2556 * 30f) + (_e2559 * vec2<f32>(0.1f, 0.015f)));
                                                    }
                                                } else {
                                                    {
                                                        let _e2565 = wp;
                                                        let _e2568 = t_sec;
                                                        wuv_a = ((_e2565 * 0.145f) + (_e2568 * vec2<f32>(0.1f, 0.01f)));
                                                        let _e2574 = wp;
                                                        let _e2577 = t_sec;
                                                        wuv_b = ((_e2574 * 0.09f) + (_e2577 * vec2<f32>(0.1f, 0.015f)));
                                                    }
                                                }
                                                let _e2583 = wuv_a;
                                                let _e2584 = textureSample(normal_map_tex, normal_map_smp, _e2583);
                                                na = _e2584.xy;
                                                let _e2587 = flags;
                                                if ((_e2587 & kFlagWaterNormalB) != 0u) {
                                                    let _e2591 = wuv_b;
                                                    let _e2592 = textureSample(layer_b_tex, layer_b_smp, _e2591);
                                                    local_57 = _e2592.xy;
                                                } else {
                                                    let _e2594 = wuv_b;
                                                    let _e2595 = textureSample(normal_map_tex, normal_map_smp, _e2594);
                                                    local_57 = _e2595.xy;
                                                }
                                                let _e2598 = local_57;
                                                nb = _e2598;
                                                let _e2600 = nb;
                                                let _e2601 = na;
                                                let _e2602 = water_overlay(_e2600, _e2601);
                                                nm = _e2602;
                                                let _e2605 = nm;
                                                t_xy = ((2f * _e2605) - vec2(1f));
                                                let _e2612 = t_xy;
                                                let _e2613 = t_xy;
                                                t_zn = sqrt(max((1f - dot(_e2612, _e2613)), 0f));
                                                let _e2620 = t_hat;
                                                let _e2622 = t_xy;
                                                let _e2625 = b_hat;
                                                let _e2626 = t_xy;
                                                let _e2630 = n_geom;
                                                let _e2631 = t_zn;
                                                n_ts = normalize((((-(_e2620) * _e2622.x) + (_e2625 * _e2626.y)) + (_e2630 * _e2631)));
                                                let _e2636 = n_geom;
                                                let _e2637 = n_ts;
                                                nw = normalize(mix(_e2636, _e2637, vec3(0.1f)));
                                            }
                                        } else {
                                            {
                                                let _e2642 = wp;
                                                let _e2647 = t_sec;
                                                s0_ = (dot(_e2642, vec2<f32>(0.82f, 0.28f)) - (_e2647 * 1.25f));
                                                let _e2652 = wp;
                                                let _e2658 = t_sec;
                                                s1_ = (dot(_e2652, vec2<f32>(-0.44f, 1.18f)) - (_e2658 * 1.65f));
                                                let _e2664 = s0_;
                                                let _e2670 = s1_;
                                                let _e2677 = s0_;
                                                let _e2683 = s1_;
                                                grad = vec2<f32>((((0.82f * cos(_e2664)) * 0.08f) - ((0.44f * cos(_e2670)) * 0.06f)), (((0.28f * cos(_e2677)) * 0.08f) + ((1.18f * cos(_e2683)) * 0.06f)));
                                                let _e2691 = n_geom;
                                                let _e2692 = t_hat;
                                                let _e2693 = grad;
                                                let _e2696 = b_hat;
                                                let _e2697 = grad;
                                                nw = normalize((_e2691 + ((_e2692 * _e2693.x) + (_e2696 * _e2697.y))));
                                            }
                                        }
                                        let _e2705 = view;
                                        let _e2706 = nw;
                                        fresnel = clamp((0.6f * (1f - abs(dot(_e2705, _e2706)))), 0f, 1f);
                                        let _e2715 = view;
                                        let _e2717 = nw;
                                        r_dir = reflect(-(_e2715), _e2717);
                                        let _e2720 = r_dir;
                                        let _e2721 = up_10;
                                        r_up = dot(_e2720, _e2721);
                                        let _e2724 = r_up;
                                        if (_e2724 < 0.02f) {
                                            {
                                                let _e2727 = r_dir;
                                                let _e2728 = up_10;
                                                let _e2730 = r_up;
                                                r_dir = normalize((_e2727 + (_e2728 * (0.02f - _e2730))));
                                            }
                                        }
                                        let _e2735 = frame;
                                        if (_e2735.shadow_far_bias.z > 0.5f) {
                                            let _e2740 = r_dir;
                                            let _e2741 = render_to_game_dir(_e2740);
                                            let _e2743 = textureSampleLevel(environment_tex, environment_smp, _e2741, 0.25f);
                                            let _e2746 = sanitize_hdr(_e2743.xyz, 32f);
                                            local_58 = _e2746;
                                        } else {
                                            let _e2747 = r_dir;
                                            let _e2748 = up_10;
                                            let _e2749 = sun_8;
                                            let _e2750 = sky_colour(_e2747, _e2748, _e2749);
                                            let _e2752 = sanitize_hdr(_e2750, 32f);
                                            local_58 = _e2752;
                                        }
                                        let _e2754 = local_58;
                                        refl = _e2754;
                                        let _e2757 = sky_col;
                                        let _e2760 = gnd_col;
                                        amb_w = ((0.7f * _e2757) + (0.3f * _e2760));
                                        let _e2764 = amb_w;
                                        let _e2765 = sun_col;
                                        e_lit = clamp((_e2764 + _e2765), vec3(0f), vec3(1f));
                                        let _e2773 = frame;
                                        if (_e2773.mat_water_deep.w > 0.5f) {
                                            let _e2778 = frame;
                                            local_59 = _e2778.mat_water_deep.xyz;
                                        } else {
                                            local_59 = vec3<f32>(0.00121f, 0.00121f, 0.00182f);
                                        }
                                        let _e2786 = local_59;
                                        c_deep = _e2786;
                                        let _e2788 = frame;
                                        if (_e2788.mat_water_deep.w > 0.5f) {
                                            let _e2793 = frame;
                                            local_60 = _e2793.mat_water_shallow.xyz;
                                        } else {
                                            local_60 = vec3<f32>(0.04971f, 0.05448f, 0.0648f);
                                        }
                                        let _e2801 = local_60;
                                        c_shallow = _e2801;
                                        let _e2803 = c_deep;
                                        let _e2804 = c_shallow;
                                        let _e2805 = fresnel;
                                        c_body = mix(_e2803, _e2804, vec3(_e2805));
                                        let _e2809 = e_lit;
                                        let _e2810 = c_body;
                                        let _e2811 = refl;
                                        let _e2812 = fresnel;
                                        c_base = (_e2809 * (_e2810 + ((_e2811 * _e2812) * 0.9f)));
                                        let _e2822 = up_10;
                                        let _e2823 = sun_8;
                                        sun_above = smoothstep(-0.04f, 0.14f, dot(_e2822, _e2823));
                                        let _e2827 = view;
                                        let _e2828 = sun_8;
                                        let _e2829 = safe_half_vec(_e2827, _e2828);
                                        h_w = _e2829;
                                        let _e2831 = nw;
                                        let _e2832 = h_w;
                                        nh_3 = clamp(dot(_e2831, _e2832), 0f, 1f);
                                        let _e2838 = shadow_scale;
                                        if (_e2838 > 0.001f) {
                                            let _e2842 = v_position_1;
                                            let _e2843 = n_geom;
                                            let _e2844 = sun_shadow_pcf(_e2842, _e2843);
                                            let _e2845 = shadow_scale;
                                            local_61 = mix(1f, _e2844, _e2845);
                                        } else {
                                            local_61 = 1f;
                                        }
                                        let _e2849 = local_61;
                                        shade_w = _e2849;
                                        let _e2851 = sun_col;
                                        let _e2852 = nh_3;
                                        let _e2854 = safe_spec_pow_hp(_e2852, 1300f);
                                        let _e2858 = fresnel;
                                        let _e2863 = shade_w;
                                        let _e2865 = sun_above;
                                        spec_col = ((((_e2851 * f32(_e2854)) * ((0.2f * _e2858) * 8f)) * _e2863) * _e2865);
                                        let _e2868 = c_base;
                                        let _e2869 = spec_col;
                                        w_col = (_e2868 + _e2869);
                                        if kMobileFast {
                                            local_62 = 4i;
                                        } else {
                                            local_62 = 24i;
                                        }
                                        let _e2875 = local_62;
                                        hl_cap_w = _e2875;
                                        let _e2877 = headlights;
                                        let _e2883 = hl_cap_w;
                                        hl_count_w = min(i32((_e2877.count_night.x + 0.5f)), _e2883);
                                        let _e2886 = headlights;
                                        hl_night_w = _e2886.count_night.y;
                                        let _e2891 = hl_count_w;
                                        let _e2895 = hl_night_w;
                                        if kMobileFast {
                                            local_63 = 0.02f;
                                        } else {
                                            local_63 = 0.004f;
                                        }
                                        let _e2899 = local_63;
                                        let _e2903 = eye_dist;
                                        if (((!(kEnvProbe) && (_e2891 > 0i)) && (_e2895 > _e2899)) && (!(kMobileFast) || (_e2903 < 110f))) {
                                            {
                                                loop {
                                                    let _e2913 = i_5;
                                                    let _e2914 = hl_count_w;
                                                    if !((_e2913 < _e2914)) {
                                                        break;
                                                    }
                                                    {
                                                        let _e2920 = i_5;
                                                        let _e2923 = headlights.beams[_e2920];
                                                        origin_1 = _e2923.origin_range.xyz;
                                                        let _e2927 = i_5;
                                                        let _e2930 = headlights.beams[_e2927];
                                                        range_1 = _e2930.origin_range.w;
                                                        let _e2934 = v_position_1;
                                                        let _e2935 = origin_1;
                                                        to_p_1 = (_e2934 - _e2935);
                                                        let _e2938 = to_p_1;
                                                        let _e2939 = to_p_1;
                                                        d2_1 = dot(_e2938, _e2939);
                                                        let _e2942 = d2_1;
                                                        let _e2943 = range_1;
                                                        let _e2944 = range_1;
                                                        let _e2947 = d2_1;
                                                        if ((_e2942 >= (_e2943 * _e2944)) || (_e2947 < 0.04f)) {
                                                            continue;
                                                        }
                                                        let _e2951 = i_5;
                                                        let _e2954 = headlights.beams[_e2951];
                                                        bdir = _e2954.dir_power.xyz;
                                                        let _e2958 = to_p_1;
                                                        let _e2959 = bdir;
                                                        if (dot(_e2958, _e2959) <= 0.15f) {
                                                            continue;
                                                        }
                                                        let _e2963 = i_5;
                                                        let _e2966 = headlights.beams[_e2963];
                                                        let _e2968 = v_position_1;
                                                        c_13 = (_e2966.proj * vec4<f32>(_e2968.x, _e2968.y, _e2968.z, 1f));
                                                        let _e2976 = c_13;
                                                        if (_e2976.w <= 0.05f) {
                                                            continue;
                                                        }
                                                        let _e2980 = c_13;
                                                        let _e2982 = c_13;
                                                        buv_1 = (((_e2980.xy / vec2(_e2982.w)) * 0.5f) + vec2(0.5f));
                                                        let _e2992 = buv_1;
                                                        let _e2996 = buv_1;
                                                        let _e3001 = buv_1;
                                                        let _e3006 = buv_1;
                                                        if ((((_e2992.x <= 0f) || (_e2996.x >= 1f)) || (_e3001.y <= 0f)) || (_e3006.y >= 1f)) {
                                                            continue;
                                                        }
                                                        let _e3011 = buv_1;
                                                        let _e3012 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e3011);
                                                        ck_1 = _e3012;
                                                        let _e3014 = ck_1;
                                                        let _e3016 = ck_1;
                                                        let _e3019 = ck_1;
                                                        let _e3022 = ck_1;
                                                        pattern = (max(max(_e3014.x, _e3016.y), _e3019.z) * max(_e3022.w, 0.25f));
                                                        let _e3028 = d2_1;
                                                        dist_1 = sqrt(_e3028);
                                                        let _e3032 = dist_1;
                                                        let _e3033 = range_1;
                                                        att_1 = pow(clamp((1f - (_e3032 / _e3033)), 0f, 1f), 1.35f);
                                                        let _e3044 = buv_1;
                                                        let _e3050 = buv_1;
                                                        let _e3057 = buv_1;
                                                        let _e3064 = buv_1;
                                                        edge_1 = (((smoothstep(0f, 0.08f, _e3044.x) * (1f - smoothstep(0.92f, 1f, _e3050.x))) * smoothstep(0f, 0.08f, _e3057.y)) * (1f - smoothstep(0.92f, 1f, _e3064.y)));
                                                        let _e3070 = to_p_1;
                                                        let _e3072 = dist_1;
                                                        l_w = vec3<f32>((-(_e3070) / vec3(_e3072)));
                                                        let _e3077 = nw;
                                                        let _e3078 = l_w;
                                                        nl_hl_1 = max(dot(_e3077, _e3078), 0f);
                                                        let _e3086 = n_geom;
                                                        let _e3087 = l_w;
                                                        let _e3092 = nl_hl_1;
                                                        facing_1 = (smoothstep(-0.05f, 0.02f, dot(_e3086, _e3087)) * mix(0.28f, 1f, _e3092));
                                                        let _e3096 = view;
                                                        let _e3097 = l_w;
                                                        let _e3098 = safe_half_vec(_e3096, _e3097);
                                                        h_hl = _e3098;
                                                        let _e3100 = nw;
                                                        let _e3101 = h_hl;
                                                        let _e3104 = safe_spec_pow(dot(_e3100, _e3101), 48f);
                                                        spec_hl = (f32(_e3104) * 0.65f);
                                                        let _e3109 = i_5;
                                                        let _e3112 = headlights.beams[_e3109];
                                                        let _e3115 = pattern;
                                                        let _e3116 = att_1;
                                                        let _e3118 = edge_1;
                                                        let _e3120 = i_5;
                                                        let _e3123 = headlights.beams[_e3120];
                                                        beam_c = (_e3112.color.xyz * (((_e3115 * _e3116) * _e3118) * _e3123.dir_power.w));
                                                        let _e3129 = hl_w_sum;
                                                        let _e3130 = beam_c;
                                                        let _e3135 = facing_1;
                                                        let _e3137 = spec_hl;
                                                        let _e3141 = fresnel;
                                                        hl_w_sum = (_e3129 + (_e3130 * ((vec3<f32>(0.08f, 0.14f, 0.15f) * _e3135) + (vec3(_e3137) * (0.35f + (0.65f * _e3141))))));
                                                    }
                                                    continuing {
                                                        let _e2917 = i_5;
                                                        i_5 = (_e2917 + 1i);
                                                    }
                                                }
                                                let _e3148 = w_col;
                                                let _e3149 = hl_w_sum;
                                                let _e3150 = hl_night_w;
                                                w_col = (_e3148 + (_e3149 * _e3150));
                                            }
                                        }
                                        let _e3153 = w_col;
                                        let _e3154 = draw;
                                        w_col = (_e3153 * _e3154.up.w);
                                        let _e3158 = w_col;
                                        let _e3159 = v_position_1;
                                        let _e3160 = up_10;
                                        let _e3161 = sun_8;
                                        let _e3162 = apply_haze(_e3158, _e3159, _e3160, _e3161);
                                        w_col = _e3162;
                                        let _e3163 = w_col;
                                        let _e3164 = out_rgb(_e3163);
                                        w_enc = _e3164;
                                        let _e3166 = has_authored_flow_uv;
                                        let _e3168 = v_colour_1;
                                        let _e3173 = v_colour_1;
                                        let _e3178 = v_colour_1;
                                        let _e3183 = v_colour_1;
                                        is_fallback_water = ((((!(_e3166) && (_e3168.x > 0.995f)) && (_e3173.y > 0.995f)) && (_e3178.z > 0.995f)) && (_e3183.w > 0.995f));
                                        let _e3189 = is_fallback_water;
                                        if _e3189 {
                                            local_64 = 0.72f;
                                        } else {
                                            let _e3191 = v_colour_1;
                                            local_64 = clamp(_e3191.y, 0f, 1f);
                                        }
                                        let _e3197 = local_64;
                                        base_opac = _e3197;
                                        let _e3199 = base_opac;
                                        let _e3201 = fresnel;
                                        wa = clamp(mix(_e3199, 1f, _e3201), 0f, 1f);
                                        let _e3207 = blend_2;
                                        let _e3209 = wa;
                                        if ((_e3207 == kAlpha) && (_e3209 < 0.004f)) {
                                            discard;
                                        }
                                        let _e3213 = blend_2;
                                        if (_e3213 == kAlpha) {
                                            let _e3215 = w_enc;
                                            let _e3216 = wa;
                                            let _e3217 = (_e3215 * _e3216);
                                            let _e3218 = wa;
                                            local_65 = vec4<f32>(_e3217.x, _e3217.y, _e3217.z, _e3218);
                                        } else {
                                            let _e3223 = w_enc;
                                            local_65 = vec4<f32>(_e3223.x, _e3223.y, _e3223.z, 1f);
                                        }
                                        let _e3230 = local_65;
                                        out_color = _e3230;
                                        return;
                                    }
                                } else {
                                    {
                                        let _e3248 = v_uv0_1;
                                        let _e3249 = draw;
                                        uv_b_saved = (_e3248 * _e3249.tint.zw);
                                        let _e3265 = flags;
                                        if ((_e3265 & kFlagTextured) != 0u) {
                                            {
                                                let _e3276 = frame;
                                                hex_global = ((((kEnableHexTiling && (kWorldPassMode != 2i)) && !(kEnvProbe)) && !(kMobileFast)) && (_e3276.shadow_bias.z > 0.5f));
                                                let _e3283 = hex_global;
                                                let _e3284 = flags;
                                                let _e3292 = flags;
                                                if ((_e3283 && ((_e3284 & 12u) != 0u)) && ((_e3292 & 1048608u) == 0u)) {
                                                    {
                                                        let _e3302 = n_geom;
                                                        let _e3303 = up_10;
                                                        ny_w = smoothstep(0.72f, 0.84f, abs(dot(_e3302, _e3303)));
                                                        let _e3311 = eye_dist;
                                                        dist_w = (1f - smoothstep(180f, 220f, f32(_e3311)));
                                                        let _e3316 = ny_w;
                                                        let _e3317 = dist_w;
                                                        hex_blend = (_e3316 * _e3317);
                                                    }
                                                }
                                                let _e3319 = hex_blend;
                                                use_hex = (_e3319 > 0.001f);
                                                let _e3322 = v_uv0_1;
                                                let _e3323 = draw;
                                                uv_a = (_e3322 * _e3323.tint.xy);
                                                let _e3328 = hex_global;
                                                if _e3328 {
                                                    {
                                                        let _e3329 = uv0_dx_quad;
                                                        let _e3330 = draw;
                                                        uv_a_dx = (_e3329 * _e3330.tint.xy);
                                                        let _e3335 = uv0_dy_quad;
                                                        let _e3336 = draw;
                                                        uv_a_dy = (_e3335 * _e3336.tint.xy);
                                                        let _e3341 = use_hex;
                                                        if _e3341 {
                                                            {
                                                                loop {
                                                                    {
                                                                        let _e3343 = uv_a;
                                                                        let _e3346 = hex_tile_setup(_e3343, (&_bw));
                                                                        hex_a = _e3346;
                                                                        let _e3347 = hex_a;
                                                                        let _e3349 = hex_a;
                                                                        let _e3351 = uv_a_dx;
                                                                        let _e3352 = hex_rot_v(_e3349.cs1_, _e3351);
                                                                        let _e3353 = hex_a;
                                                                        let _e3355 = uv_a_dy;
                                                                        let _e3356 = hex_rot_v(_e3353.cs1_, _e3355);
                                                                        let _e3357 = textureSampleGrad(albedo_tex, albedo_smp, _e3347.uv1_, _e3352, _e3356);
                                                                        _c1_ = _e3357;
                                                                        let _e3359 = hex_a;
                                                                        let _e3361 = hex_a;
                                                                        let _e3363 = uv_a_dx;
                                                                        let _e3364 = hex_rot_v(_e3361.cs2_, _e3363);
                                                                        let _e3365 = hex_a;
                                                                        let _e3367 = uv_a_dy;
                                                                        let _e3368 = hex_rot_v(_e3365.cs2_, _e3367);
                                                                        let _e3369 = textureSampleGrad(albedo_tex, albedo_smp, _e3359.uv2_, _e3364, _e3368);
                                                                        _c2_ = _e3369;
                                                                        let _e3371 = hex_a;
                                                                        let _e3373 = hex_a;
                                                                        let _e3375 = uv_a_dx;
                                                                        let _e3376 = hex_rot_v(_e3373.cs3_, _e3375);
                                                                        let _e3377 = hex_a;
                                                                        let _e3379 = uv_a_dy;
                                                                        let _e3380 = hex_rot_v(_e3377.cs3_, _e3379);
                                                                        let _e3381 = textureSampleGrad(albedo_tex, albedo_smp, _e3371.uv3_, _e3376, _e3380);
                                                                        _c3_ = _e3381;
                                                                        let _e3383 = _c1_;
                                                                        let _e3384 = _c2_;
                                                                        let _e3385 = _c3_;
                                                                        let _e3386 = _bw;
                                                                        let _e3387 = hex_tile_weights(_e3383, _e3384, _e3385, _e3386);
                                                                        hex_w_a = _e3387;
                                                                        let _e3388 = _c1_;
                                                                        let _e3389 = hex_w_a;
                                                                        let _e3392 = _c2_;
                                                                        let _e3393 = hex_w_a;
                                                                        let _e3397 = _c3_;
                                                                        let _e3398 = hex_w_a;
                                                                        t_1 = (((_e3388 * _e3389.x) + (_e3392 * _e3393.y)) + (_e3397 * _e3398.z));
                                                                    }
                                                                    if true {
                                                                        break;
                                                                    }
                                                                }
                                                                let _e3404 = hex_blend;
                                                                if (_e3404 < 0.999f) {
                                                                    {
                                                                        let _e3407 = uv_a;
                                                                        let _e3408 = uv_a_dx;
                                                                        let _e3409 = uv_a_dy;
                                                                        let _e3410 = textureSampleGrad(albedo_tex, albedo_smp, _e3407, _e3408, _e3409);
                                                                        let _e3411 = t_1;
                                                                        let _e3412 = hex_blend;
                                                                        t_1 = mix(_e3410, _e3411, vec4(_e3412));
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e3415 = uv_a;
                                                                let _e3416 = uv_a_dx;
                                                                let _e3417 = uv_a_dy;
                                                                let _e3418 = textureSampleGrad(albedo_tex, albedo_smp, _e3415, _e3416, _e3417);
                                                                t_1 = _e3418;
                                                            }
                                                        }
                                                    }
                                                } else {
                                                    {
                                                        let _e3421 = have_early_cutout;
                                                        if ((kWorldPassMode == 2i) && _e3421) {
                                                            let _e3423 = early_cutout_t;
                                                            local_66 = _e3423;
                                                        } else {
                                                            let _e3424 = uv_a;
                                                            let _e3425 = textureSample(albedo_tex, albedo_smp, _e3424);
                                                            local_66 = _e3425;
                                                        }
                                                        let _e3427 = local_66;
                                                        t_1 = _e3427;
                                                    }
                                                }
                                                let _e3430 = flags;
                                                if ((kWorldPassMode != 2i) && ((_e3430 & 12u) != 0u)) {
                                                    {
                                                        let _e3438 = v_uv0_1;
                                                        let _e3439 = draw;
                                                        uv_b = (_e3438 * _e3439.tint.zw);
                                                        let _e3444 = uv_b;
                                                        uv_b_saved = _e3444;
                                                        let _e3446 = hex_global;
                                                        if _e3446 {
                                                            {
                                                                let _e3447 = uv0_dx_quad;
                                                                let _e3448 = draw;
                                                                uv_b_dx = (_e3447 * _e3448.tint.zw);
                                                                let _e3453 = uv0_dy_quad;
                                                                let _e3454 = draw;
                                                                uv_b_dy = (_e3453 * _e3454.tint.zw);
                                                                let _e3459 = use_hex;
                                                                if _e3459 {
                                                                    {
                                                                        loop {
                                                                            {
                                                                                let _e3461 = uv_b;
                                                                                let _e3464 = hex_tile_setup(_e3461, (&_bw_1));
                                                                                hex_b = _e3464;
                                                                                let _e3465 = hex_b;
                                                                                let _e3467 = hex_b;
                                                                                let _e3469 = uv_b_dx;
                                                                                let _e3470 = hex_rot_v(_e3467.cs1_, _e3469);
                                                                                let _e3471 = hex_b;
                                                                                let _e3473 = uv_b_dy;
                                                                                let _e3474 = hex_rot_v(_e3471.cs1_, _e3473);
                                                                                let _e3475 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3465.uv1_, _e3470, _e3474);
                                                                                _c1_1 = _e3475;
                                                                                let _e3477 = hex_b;
                                                                                let _e3479 = hex_b;
                                                                                let _e3481 = uv_b_dx;
                                                                                let _e3482 = hex_rot_v(_e3479.cs2_, _e3481);
                                                                                let _e3483 = hex_b;
                                                                                let _e3485 = uv_b_dy;
                                                                                let _e3486 = hex_rot_v(_e3483.cs2_, _e3485);
                                                                                let _e3487 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3477.uv2_, _e3482, _e3486);
                                                                                _c2_1 = _e3487;
                                                                                let _e3489 = hex_b;
                                                                                let _e3491 = hex_b;
                                                                                let _e3493 = uv_b_dx;
                                                                                let _e3494 = hex_rot_v(_e3491.cs3_, _e3493);
                                                                                let _e3495 = hex_b;
                                                                                let _e3497 = uv_b_dy;
                                                                                let _e3498 = hex_rot_v(_e3495.cs3_, _e3497);
                                                                                let _e3499 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3489.uv3_, _e3494, _e3498);
                                                                                _c3_1 = _e3499;
                                                                                let _e3501 = _c1_1;
                                                                                let _e3502 = _c2_1;
                                                                                let _e3503 = _c3_1;
                                                                                let _e3504 = _bw_1;
                                                                                let _e3505 = hex_tile_weights(_e3501, _e3502, _e3503, _e3504);
                                                                                hex_w_b = _e3505;
                                                                                let _e3506 = _c1_1;
                                                                                let _e3507 = hex_w_b;
                                                                                let _e3510 = _c2_1;
                                                                                let _e3511 = hex_w_b;
                                                                                let _e3515 = _c3_1;
                                                                                let _e3516 = hex_w_b;
                                                                                b_2 = (((_e3506 * _e3507.x) + (_e3510 * _e3511.y)) + (_e3515 * _e3516.z));
                                                                            }
                                                                            if true {
                                                                                break;
                                                                            }
                                                                        }
                                                                        let _e3522 = hex_blend;
                                                                        if (_e3522 < 0.999f) {
                                                                            {
                                                                                let _e3525 = uv_b;
                                                                                let _e3526 = uv_b_dx;
                                                                                let _e3527 = uv_b_dy;
                                                                                let _e3528 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3525, _e3526, _e3527);
                                                                                let _e3529 = b_2;
                                                                                let _e3530 = hex_blend;
                                                                                b_2 = mix(_e3528, _e3529, vec4(_e3530));
                                                                            }
                                                                        }
                                                                    }
                                                                } else {
                                                                    {
                                                                        let _e3533 = uv_b;
                                                                        let _e3534 = uv_b_dx;
                                                                        let _e3535 = uv_b_dy;
                                                                        let _e3536 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3533, _e3534, _e3535);
                                                                        b_2 = _e3536;
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e3537 = uv_b;
                                                                let _e3538 = textureSample(layer_b_tex, layer_b_smp, _e3537);
                                                                b_2 = _e3538;
                                                            }
                                                        }
                                                        let _e3539 = flags;
                                                        if ((_e3539 & kFlagSplat) != 0u) {
                                                            {
                                                                let _e3543 = v_uv1_1;
                                                                let _e3544 = textureSample(splat_map_tex, splat_map_smp, _e3543);
                                                                sp = _e3544;
                                                                let _e3546 = sp;
                                                                layer_b_w = clamp(_e3546.x, 0f, 1f);
                                                                let _e3551 = t_1;
                                                                let _e3552 = b_2;
                                                                let _e3553 = layer_b_w;
                                                                t_1 = mix(_e3551, _e3552, vec4(_e3553));
                                                                let _e3556 = flags;
                                                                if ((_e3556 & kFlagLayerC) != 0u) {
                                                                    {
                                                                        let _e3560 = draw;
                                                                        tc = unpack2x16float(bitcast<u32>(_e3560.params.w));
                                                                        let _e3566 = tc;
                                                                        if (abs(_e3566.x) < 0.0001f) {
                                                                            let _e3572 = draw;
                                                                            tc.x = _e3572.tint.z;
                                                                        }
                                                                        let _e3575 = tc;
                                                                        if (abs(_e3575.y) < 0.0001f) {
                                                                            let _e3581 = draw;
                                                                            tc.y = _e3581.tint.w;
                                                                        }
                                                                        let _e3584 = v_uv0_1;
                                                                        let _e3585 = tc;
                                                                        uv_c = (_e3584 * _e3585);
                                                                        let _e3589 = hex_global;
                                                                        if _e3589 {
                                                                            {
                                                                                let _e3590 = uv0_dx_quad;
                                                                                let _e3591 = tc;
                                                                                uv_c_dx = (_e3590 * _e3591);
                                                                                let _e3594 = uv0_dy_quad;
                                                                                let _e3595 = tc;
                                                                                uv_c_dy = (_e3594 * _e3595);
                                                                                let _e3598 = use_hex;
                                                                                if _e3598 {
                                                                                    {
                                                                                        loop {
                                                                                            {
                                                                                                loop {
                                                                                                    {
                                                                                                        let _e3602 = uv_c;
                                                                                                        let _e3605 = hex_tile_setup(_e3602, (&_bw_2));
                                                                                                        _hs = _e3605;
                                                                                                        let _e3606 = _hs;
                                                                                                        let _e3608 = _hs;
                                                                                                        let _e3610 = uv_c_dx;
                                                                                                        let _e3611 = hex_rot_v(_e3608.cs1_, _e3610);
                                                                                                        let _e3612 = _hs;
                                                                                                        let _e3614 = uv_c_dy;
                                                                                                        let _e3615 = hex_rot_v(_e3612.cs1_, _e3614);
                                                                                                        let _e3616 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3606.uv1_, _e3611, _e3615);
                                                                                                        _c1_2 = _e3616;
                                                                                                        let _e3618 = _hs;
                                                                                                        let _e3620 = _hs;
                                                                                                        let _e3622 = uv_c_dx;
                                                                                                        let _e3623 = hex_rot_v(_e3620.cs2_, _e3622);
                                                                                                        let _e3624 = _hs;
                                                                                                        let _e3626 = uv_c_dy;
                                                                                                        let _e3627 = hex_rot_v(_e3624.cs2_, _e3626);
                                                                                                        let _e3628 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3618.uv2_, _e3623, _e3627);
                                                                                                        _c2_2 = _e3628;
                                                                                                        let _e3630 = _hs;
                                                                                                        let _e3632 = _hs;
                                                                                                        let _e3634 = uv_c_dx;
                                                                                                        let _e3635 = hex_rot_v(_e3632.cs3_, _e3634);
                                                                                                        let _e3636 = _hs;
                                                                                                        let _e3638 = uv_c_dy;
                                                                                                        let _e3639 = hex_rot_v(_e3636.cs3_, _e3638);
                                                                                                        let _e3640 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3630.uv3_, _e3635, _e3639);
                                                                                                        _c3_2 = _e3640;
                                                                                                        let _e3642 = _c1_2;
                                                                                                        let _e3643 = _c2_2;
                                                                                                        let _e3644 = _c3_2;
                                                                                                        let _e3645 = _bw_2;
                                                                                                        let _e3646 = hex_tile_weights(_e3642, _e3643, _e3644, _e3645);
                                                                                                        _hw = _e3646;
                                                                                                        let _e3647 = _c1_2;
                                                                                                        let _e3648 = _hw;
                                                                                                        let _e3651 = _c2_2;
                                                                                                        let _e3652 = _hw;
                                                                                                        let _e3656 = _c3_2;
                                                                                                        let _e3657 = _hw;
                                                                                                        c_14 = (((_e3647 * _e3648.x) + (_e3651 * _e3652.y)) + (_e3656 * _e3657.z));
                                                                                                    }
                                                                                                    if true {
                                                                                                        break;
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                            if true {
                                                                                                break;
                                                                                            }
                                                                                        }
                                                                                        let _e3665 = hex_blend;
                                                                                        if (_e3665 < 0.999f) {
                                                                                            {
                                                                                                let _e3668 = uv_c;
                                                                                                let _e3669 = uv_c_dx;
                                                                                                let _e3670 = uv_c_dy;
                                                                                                let _e3671 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3668, _e3669, _e3670);
                                                                                                let _e3672 = c_14;
                                                                                                let _e3673 = hex_blend;
                                                                                                c_14 = mix(_e3671, _e3672, vec4(_e3673));
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                } else {
                                                                                    {
                                                                                        let _e3676 = uv_c;
                                                                                        let _e3677 = uv_c_dx;
                                                                                        let _e3678 = uv_c_dy;
                                                                                        let _e3679 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3676, _e3677, _e3678);
                                                                                        c_14 = _e3679;
                                                                                    }
                                                                                }
                                                                            }
                                                                        } else {
                                                                            {
                                                                                let _e3680 = uv_c;
                                                                                let _e3681 = textureSample(layer_c_tex, layer_c_smp, _e3680);
                                                                                c_14 = _e3681;
                                                                            }
                                                                        }
                                                                        let _e3682 = sp;
                                                                        let _e3684 = c_14;
                                                                        wc = clamp((_e3682.y * _e3684.w), 0f, 1f);
                                                                        let _e3691 = wc;
                                                                        layer_c_w = _e3691;
                                                                        let _e3692 = t_1;
                                                                        let _e3693 = c_14;
                                                                        let _e3694 = wc;
                                                                        t_1 = mix(_e3692, _e3693, vec4(_e3694));
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e3701 = eye_dist;
                                                                let _e3706 = flags;
                                                                let _e3711 = flags;
                                                                if (((!(kEnvProbe) && (!(kMobileFast) || (_e3701 < 50f))) && ((_e3706 & kFlagRoad) != 0u)) && ((_e3711 & kFlagRoadNoise) != 0u)) {
                                                                    {
                                                                        let _e3716 = v_uv0_1;
                                                                        let _e3719 = textureSample(splat_map_tex, splat_map_smp, (_e3716 * 0.5f));
                                                                        road_noise_luma = dot(_e3719.xyz, vec3<f32>(0.299f, 0.587f, 0.114f));
                                                                        let _e3726 = road_noise_luma;
                                                                        noise_edge = ((_e3726 - 0.5f) * 0.3f);
                                                                    }
                                                                }
                                                                let _e3731 = v_colour_1;
                                                                raw_b = clamp(_e3731.x, 0f, 1f);
                                                                let _e3739 = raw_b;
                                                                let _e3744 = raw_b;
                                                                edge_mask_b = (smoothstep(0f, 0.12f, _e3739) * (1f - smoothstep(0.88f, 1f, _e3744)));
                                                                let _e3749 = raw_b;
                                                                let _e3750 = noise_edge;
                                                                let _e3751 = edge_mask_b;
                                                                layer_b_w = clamp((_e3749 + (_e3750 * _e3751)), 0f, 1f);
                                                                let _e3757 = t_1;
                                                                let _e3758 = b_2;
                                                                let _e3759 = layer_b_w;
                                                                t_1 = mix(_e3757, _e3758, vec4(_e3759));
                                                                let _e3762 = flags;
                                                                if ((_e3762 & kFlagLayerC) != 0u) {
                                                                    {
                                                                        let _e3766 = draw;
                                                                        tc_1 = unpack2x16float(bitcast<u32>(_e3766.params.w));
                                                                        let _e3772 = tc_1;
                                                                        if (abs(_e3772.x) < 0.0001f) {
                                                                            let _e3778 = draw;
                                                                            tc_1.x = _e3778.tint.z;
                                                                        }
                                                                        let _e3781 = tc_1;
                                                                        if (abs(_e3781.y) < 0.0001f) {
                                                                            let _e3787 = draw;
                                                                            tc_1.y = _e3787.tint.w;
                                                                        }
                                                                        let _e3790 = v_uv0_1;
                                                                        let _e3791 = tc_1;
                                                                        uv_c_1 = (_e3790 * _e3791);
                                                                        let _e3795 = hex_global;
                                                                        if _e3795 {
                                                                            {
                                                                                let _e3796 = uv0_dx_quad;
                                                                                let _e3797 = tc_1;
                                                                                uv_c_dx_1 = (_e3796 * _e3797);
                                                                                let _e3800 = uv0_dy_quad;
                                                                                let _e3801 = tc_1;
                                                                                uv_c_dy_1 = (_e3800 * _e3801);
                                                                                let _e3804 = use_hex;
                                                                                if _e3804 {
                                                                                    {
                                                                                        loop {
                                                                                            {
                                                                                                loop {
                                                                                                    {
                                                                                                        let _e3808 = uv_c_1;
                                                                                                        let _e3811 = hex_tile_setup(_e3808, (&_bw_3));
                                                                                                        _hs_1 = _e3811;
                                                                                                        let _e3812 = _hs_1;
                                                                                                        let _e3814 = _hs_1;
                                                                                                        let _e3816 = uv_c_dx_1;
                                                                                                        let _e3817 = hex_rot_v(_e3814.cs1_, _e3816);
                                                                                                        let _e3818 = _hs_1;
                                                                                                        let _e3820 = uv_c_dy_1;
                                                                                                        let _e3821 = hex_rot_v(_e3818.cs1_, _e3820);
                                                                                                        let _e3822 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3812.uv1_, _e3817, _e3821);
                                                                                                        _c1_3 = _e3822;
                                                                                                        let _e3824 = _hs_1;
                                                                                                        let _e3826 = _hs_1;
                                                                                                        let _e3828 = uv_c_dx_1;
                                                                                                        let _e3829 = hex_rot_v(_e3826.cs2_, _e3828);
                                                                                                        let _e3830 = _hs_1;
                                                                                                        let _e3832 = uv_c_dy_1;
                                                                                                        let _e3833 = hex_rot_v(_e3830.cs2_, _e3832);
                                                                                                        let _e3834 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3824.uv2_, _e3829, _e3833);
                                                                                                        _c2_3 = _e3834;
                                                                                                        let _e3836 = _hs_1;
                                                                                                        let _e3838 = _hs_1;
                                                                                                        let _e3840 = uv_c_dx_1;
                                                                                                        let _e3841 = hex_rot_v(_e3838.cs3_, _e3840);
                                                                                                        let _e3842 = _hs_1;
                                                                                                        let _e3844 = uv_c_dy_1;
                                                                                                        let _e3845 = hex_rot_v(_e3842.cs3_, _e3844);
                                                                                                        let _e3846 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3836.uv3_, _e3841, _e3845);
                                                                                                        _c3_3 = _e3846;
                                                                                                        let _e3848 = _c1_3;
                                                                                                        let _e3849 = _c2_3;
                                                                                                        let _e3850 = _c3_3;
                                                                                                        let _e3851 = _bw_3;
                                                                                                        let _e3852 = hex_tile_weights(_e3848, _e3849, _e3850, _e3851);
                                                                                                        _hw_1 = _e3852;
                                                                                                        let _e3853 = _c1_3;
                                                                                                        let _e3854 = _hw_1;
                                                                                                        let _e3857 = _c2_3;
                                                                                                        let _e3858 = _hw_1;
                                                                                                        let _e3862 = _c3_3;
                                                                                                        let _e3863 = _hw_1;
                                                                                                        c_15 = (((_e3853 * _e3854.x) + (_e3857 * _e3858.y)) + (_e3862 * _e3863.z));
                                                                                                    }
                                                                                                    if true {
                                                                                                        break;
                                                                                                    }
                                                                                                }
                                                                                            }
                                                                                            if true {
                                                                                                break;
                                                                                            }
                                                                                        }
                                                                                        let _e3871 = hex_blend;
                                                                                        if (_e3871 < 0.999f) {
                                                                                            {
                                                                                                let _e3874 = uv_c_1;
                                                                                                let _e3875 = uv_c_dx_1;
                                                                                                let _e3876 = uv_c_dy_1;
                                                                                                let _e3877 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3874, _e3875, _e3876);
                                                                                                let _e3878 = c_15;
                                                                                                let _e3879 = hex_blend;
                                                                                                c_15 = mix(_e3877, _e3878, vec4(_e3879));
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                } else {
                                                                                    {
                                                                                        let _e3882 = uv_c_1;
                                                                                        let _e3883 = uv_c_dx_1;
                                                                                        let _e3884 = uv_c_dy_1;
                                                                                        let _e3885 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3882, _e3883, _e3884);
                                                                                        c_15 = _e3885;
                                                                                    }
                                                                                }
                                                                            }
                                                                        } else {
                                                                            {
                                                                                let _e3886 = uv_c_1;
                                                                                let _e3887 = textureSample(layer_c_tex, layer_c_smp, _e3886);
                                                                                c_15 = _e3887;
                                                                            }
                                                                        }
                                                                        let _e3888 = v_colour_1;
                                                                        raw_c = clamp(_e3888.y, 0f, 1f);
                                                                        let _e3896 = raw_c;
                                                                        let _e3901 = raw_c;
                                                                        edge_mask_c = (smoothstep(0f, 0.12f, _e3896) * (1f - smoothstep(0.88f, 1f, _e3901)));
                                                                        let _e3906 = raw_c;
                                                                        let _e3907 = noise_edge;
                                                                        let _e3908 = edge_mask_c;
                                                                        layer_c_w = clamp((_e3906 + (_e3907 * _e3908)), 0f, 1f);
                                                                        let _e3914 = t_1;
                                                                        let _e3915 = c_15;
                                                                        let _e3916 = layer_c_w;
                                                                        t_1 = mix(_e3914, _e3915, vec4(_e3916));
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e3923 = flags;
                                                if (((kWorldPassMode != 2i) && !(kEnvProbe)) && ((_e3923 & kFlagRoad) != 0u)) {
                                                    {
                                                        let _e3928 = flags;
                                                        let _e3933 = eye_dist;
                                                        if (((_e3928 & kFlagRoadNoise) != 0u) && (!(kMobileFast) || (_e3933 < 50f))) {
                                                            {
                                                                let _e3938 = road_noise_luma;
                                                                if (_e3938 >= 0f) {
                                                                    let _e3941 = road_noise_luma;
                                                                    local_67 = _e3941;
                                                                } else {
                                                                    let _e3942 = v_uv0_1;
                                                                    let _e3945 = textureSample(splat_map_tex, splat_map_smp, (_e3942 * 0.5f));
                                                                    local_67 = dot(_e3945.xyz, vec3<f32>(0.299f, 0.587f, 0.114f));
                                                                }
                                                                let _e3953 = local_67;
                                                                rn_spec = _e3953;
                                                                let _e3955 = road_spec_mod;
                                                                let _e3958 = rn_spec;
                                                                road_spec_mod = (_e3955 * mix(0.88f, 1.12f, _e3958));
                                                            }
                                                        }
                                                        let _e3961 = flags;
                                                        let _e3966 = eye_dist;
                                                        if (((_e3961 & kFlagRoadModulate) != 0u) && (!(kMobileFast) || (_e3966 < 85f))) {
                                                            {
                                                                let _e3971 = v_uv1_1;
                                                                let _e3972 = textureSample(spec_map_tex, spec_map_smp, _e3971);
                                                                r_mod = _e3972.xyz;
                                                                let _e3975 = t_1;
                                                                let _e3977 = t_1;
                                                                let _e3983 = r_mod;
                                                                let _e3990 = (_e3977.xyz * clamp(mix(vec3(0.82f), vec3(1.16f), _e3983), vec3(0.75f), vec3(1.22f)));
                                                                t_1.x = _e3990.x;
                                                                t_1.y = _e3990.y;
                                                                t_1.z = _e3990.z;
                                                                let _e3997 = road_spec_mod;
                                                                let _e4000 = r_mod;
                                                                road_spec_mod = (_e3997 * mix(0.86f, 1.14f, dot(_e4000, vec3(0.3333f))));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e4006 = flags;
                                                if ((_e4006 & kFlagVertexLit) != 0u) {
                                                    {
                                                        let _e4010 = v_colour_1;
                                                        vc = max(_e4010.xyz, vec3(0f));
                                                        let _e4016 = t_1;
                                                        let _e4018 = t_1;
                                                        if kMobileFast {
                                                            let _e4020 = vc;
                                                            let _e4021 = vc;
                                                            local_68 = (_e4020 * _e4021);
                                                        } else {
                                                            let _e4023 = vc;
                                                            local_68 = pow(_e4023, vec3(2.2f));
                                                        }
                                                        let _e4028 = local_68;
                                                        let _e4029 = (_e4018.xyz * _e4028);
                                                        t_1.x = _e4029.x;
                                                        t_1.y = _e4029.y;
                                                        t_1.z = _e4029.z;
                                                    }
                                                }
                                            }
                                        } else {
                                            let _e4036 = flags;
                                            if ((_e4036 & kFlagVertexLit) != 0u) {
                                                {
                                                    let _e4040 = v_colour_1;
                                                    vc_1 = max(_e4040.xyz, vec3(0f));
                                                    if kMobileFast {
                                                        let _e4046 = vc_1;
                                                        let _e4047 = vc_1;
                                                        local_69 = (_e4046 * _e4047);
                                                    } else {
                                                        let _e4049 = vc_1;
                                                        local_69 = pow(_e4049, vec3(2.2f));
                                                    }
                                                    let _e4054 = local_69;
                                                    let _e4055 = draw;
                                                    let _e4058 = (_e4054 * _e4055.tint.xyz);
                                                    let _e4059 = v_colour_1;
                                                    t_1 = vec4<f32>(_e4058.x, _e4058.y, _e4058.z, _e4059.w);
                                                }
                                            } else {
                                                {
                                                    let _e4065 = draw;
                                                    let _e4067 = _e4065.tint.xyz;
                                                    t_1 = vec4<f32>(_e4067.x, _e4067.y, _e4067.z, 1f);
                                                }
                                            }
                                        }
                                        let _e4078 = blend_2;
                                        if (((kWorldPassMode == 3i) || (kWorldPassMode == 5i)) && (_e4078 == kAdditive)) {
                                            {
                                                let _e4081 = t_1;
                                                add_col = _e4081;
                                                let _e4083 = flags;
                                                let _e4087 = flags;
                                                let _e4092 = flags;
                                                if ((((_e4083 & kFlagTextured) != 0u) && ((_e4087 & kFlagVertexBlend) != 0u)) && ((_e4092 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e4097 = frame;
                                                        t_sec_1 = _e4097.env_basis_x.w;
                                                        let _e4101 = v_uv0_1;
                                                        let _e4102 = draw;
                                                        base_uv = (_e4101 * _e4102.tint.xy);
                                                        let _e4107 = base_uv;
                                                        let _e4109 = t_sec_1;
                                                        let _e4115 = textureSample(albedo_tex, albedo_smp, (_e4107 + vec2<f32>(0f, (-(_e4109) * 0.78f))));
                                                        f1_ = _e4115;
                                                        let _e4117 = base_uv;
                                                        let _e4123 = t_sec_1;
                                                        let _e4129 = textureSample(albedo_tex, albedo_smp, ((_e4117 * vec2<f32>(1.12f, 0.92f)) + vec2<f32>(0.17f, (-(_e4123) * 1.24f))));
                                                        f2_ = _e4129;
                                                        let _e4131 = f1_;
                                                        let _e4133 = f2_;
                                                        let _e4137 = mix(_e4131.xyz, _e4133.xyz, vec3(0.42f));
                                                        let _e4138 = f1_;
                                                        let _e4140 = f2_;
                                                        add_col = vec4<f32>(_e4137.x, _e4137.y, _e4137.z, clamp(max(_e4138.w, (_e4140.w * 0.85f)), 0f, 1f));
                                                        let _e4152 = v_uv0_1;
                                                        let _e4153 = draw;
                                                        let _e4158 = t_sec_1;
                                                        let _e4164 = textureSample(layer_b_tex, layer_b_smp, ((_e4152 * _e4153.tint.zw) + vec2<f32>(0f, (-(_e4158) * 0.45f))));
                                                        op = _e4164;
                                                        let _e4167 = add_col;
                                                        let _e4169 = op;
                                                        if (_e4169.w < 0.99f) {
                                                            let _e4173 = op;
                                                            local_70 = _e4173.w;
                                                        } else {
                                                            let _e4175 = op;
                                                            local_70 = dot(_e4175.xyz, vec3(0.3333f));
                                                        }
                                                        let _e4181 = local_70;
                                                        add_col.w = (_e4167.w * clamp(_e4181, 0f, 1f));
                                                        let _e4189 = up_10;
                                                        let _e4190 = sun_8;
                                                        sun_above_a = smoothstep(-0.04f, 0.16f, dot(_e4189, _e4190));
                                                        let _e4194 = sky_col;
                                                        let _e4197 = sun_col;
                                                        let _e4199 = sun_above_a;
                                                        foam_lit = ((_e4194 * 0.78f) + (_e4197 * (0.48f * _e4199)));
                                                        let _e4204 = add_col;
                                                        let _e4206 = add_col;
                                                        let _e4208 = foam_lit;
                                                        let _e4214 = (_e4206.xyz * clamp(_e4208, vec3(0.04f), vec3(1.15f)));
                                                        add_col.x = _e4214.x;
                                                        add_col.y = _e4214.y;
                                                        add_col.z = _e4214.z;
                                                        let _e4222 = add_col;
                                                        let _e4224 = frame;
                                                        add_col.w = clamp((_e4222.w * clamp(_e4224.mat_foliage_water.w, 0f, 2.5f)), 0f, 1f);
                                                    }
                                                }
                                                let _e4234 = add_col;
                                                let _e4236 = add_col;
                                                let _e4239 = v_colour_1;
                                                let _e4242 = draw;
                                                let _e4246 = v_position_1;
                                                let _e4247 = up_10;
                                                let _e4248 = haze_transmittance(_e4246, _e4247);
                                                add_lin = ((((_e4234.xyz * _e4236.w) * _e4239.w) * _e4242.up.w) * _e4248);
                                                let _e4251 = add_lin;
                                                let _e4252 = out_rgb(_e4251);
                                                out_color = vec4<f32>(_e4252.x, _e4252.y, _e4252.z, 0f);
                                                return;
                                            }
                                        } else {
                                            {
                                                let _e4263 = blend_2;
                                                if (((kWorldPassMode == 2i) || (kWorldPassMode == 3i)) && (_e4263 == kCoverage)) {
                                                    {
                                                        let _e4268 = have_early_cutout;
                                                        if ((kWorldPassMode == 2i) && _e4268) {
                                                            {
                                                                let _e4270 = early_a2c_alpha;
                                                                a2c_alpha = _e4270;
                                                            }
                                                        } else {
                                                            {
                                                                let _e4271 = t_1;
                                                                let _e4273 = fwidth(_e4271.w);
                                                                a_fw = clamp(max(_e4273, 0.0001f), 0.015f, 0.16f);
                                                                let _e4280 = t_1;
                                                                if (_e4280.w >= 0.85f) {
                                                                    local_71 = 1f;
                                                                } else {
                                                                    let _e4285 = t_1;
                                                                    let _e4289 = a_fw;
                                                                    local_71 = clamp((((_e4285.w - 0.42f) / _e4289) + 0.5f), 0f, 1f);
                                                                }
                                                                let _e4297 = local_71;
                                                                a2c_alpha = _e4297;
                                                                let _e4298 = flags;
                                                                let _e4302 = t_1;
                                                                let _e4307 = a2c_alpha;
                                                                if ((((_e4298 & kFlagAlphaTest) != 0u) && (_e4302.w < 0.42f)) || (_e4307 <= 0.004f)) {
                                                                    discard;
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e4311 = flags;
                                                if ((_e4311 & kFlagBillboard) != 0u) {
                                                    {
                                                        let _e4315 = v_colour_1;
                                                        bvc = max(_e4315.xyz, vec3(0f));
                                                        let _e4321 = t_1;
                                                        let _e4323 = t_1;
                                                        if kMobileFast {
                                                            let _e4326 = bvc;
                                                            let _e4329 = bvc;
                                                            local_72 = (_e4326 * mix(vec3(1f), sqrt(_e4329), vec3(0.7f)));
                                                        } else {
                                                            let _e4335 = bvc;
                                                            local_72 = pow(_e4335, vec3(1.35f));
                                                        }
                                                        let _e4340 = local_72;
                                                        let _e4342 = (_e4323.xyz * (1.85f * _e4340));
                                                        t_1.x = _e4342.x;
                                                        t_1.y = _e4342.y;
                                                        t_1.z = _e4342.z;
                                                    }
                                                }
                                                let _e4349 = n_geom;
                                                n_16 = _e4349;
                                                let _e4356 = flags;
                                                let _e4361 = flags;
                                                let _e4366 = flags;
                                                let _e4374 = flags;
                                                if (((((!(kEnvProbe) && !(kMobileFast)) && ((_e4356 & kFlagNormalMap) != 0u)) && ((_e4361 & kFlagBillboard) == 0u)) && ((_e4366 & 12u) != 0u)) && ((_e4374 & kFlagRoadModulate) == 0u)) {
                                                    {
                                                        let _e4379 = flags;
                                                        let _e4386 = flags;
                                                        explicit_norm_b = (((_e4379 & 1081344u) == 0u) && ((_e4386 & kFlagWaterNormalB) != 0u));
                                                        let _e4392 = explicit_norm_b;
                                                        if _e4392 {
                                                            {
                                                                spec_slot_is_norm_b = true;
                                                            }
                                                        } else {
                                                            let _e4394 = flags;
                                                            if ((_e4394 & kFlagSpecMap) != 0u) {
                                                                {
                                                                    let _e4401 = textureSampleLevel(spec_map_tex, spec_map_smp, vec2(0.5f), 10f);
                                                                    sp_avg = _e4401;
                                                                    let _e4403 = sp_avg;
                                                                    let _e4407 = sp_avg;
                                                                    let _e4412 = sp_avg;
                                                                    let _e4420 = sp_avg;
                                                                    if ((((_e4403.z < 0.001f) && (_e4407.w > 0.995f)) && (abs((_e4412.x - 0.5f)) < 0.2f)) && (abs((_e4420.y - 0.5f)) < 0.2f)) {
                                                                        {
                                                                            spec_slot_is_norm_b = true;
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e4430 = flags;
                                                let _e4435 = flags;
                                                let _e4440 = draw;
                                                if (((!(kEnvProbe) && ((_e4430 & kFlagNormalMap) != 0u)) && ((_e4435 & kFlagBillboard) == 0u)) && (_e4440.params.z < 0.5f)) {
                                                    {
                                                        if kMobileFast {
                                                            let _e4446 = flags;
                                                            if ((_e4446 & kFlagRoad) != 0u) {
                                                                local_73 = 24f;
                                                            } else {
                                                                local_73 = 22f;
                                                            }
                                                            let _e4453 = local_73;
                                                            local_75 = _e4453;
                                                        } else {
                                                            let _e4454 = flags;
                                                            if ((_e4454 & kFlagRoad) != 0u) {
                                                                local_74 = 95f;
                                                            } else {
                                                                local_74 = 75f;
                                                            }
                                                            let _e4461 = local_74;
                                                            local_75 = _e4461;
                                                        }
                                                        let _e4463 = local_75;
                                                        nm_near = _e4463;
                                                        if kMobileFast {
                                                            let _e4465 = flags;
                                                            if ((_e4465 & kFlagRoad) != 0u) {
                                                                local_76 = 44f;
                                                            } else {
                                                                local_76 = 40f;
                                                            }
                                                            let _e4472 = local_76;
                                                            local_78 = _e4472;
                                                        } else {
                                                            let _e4473 = flags;
                                                            if ((_e4473 & kFlagRoad) != 0u) {
                                                                local_77 = 165f;
                                                            } else {
                                                                local_77 = 130f;
                                                            }
                                                            let _e4480 = local_77;
                                                            local_78 = _e4480;
                                                        }
                                                        let _e4482 = local_78;
                                                        nm_far = _e4482;
                                                        let _e4485 = nm_near;
                                                        let _e4486 = nm_far;
                                                        let _e4487 = eye_dist;
                                                        fade_nm = (1f - smoothstep(_e4485, _e4486, _e4487));
                                                        let _e4491 = fade_nm;
                                                        if (_e4491 > 0.001f) {
                                                            {
                                                                let _e4499 = frame;
                                                                hex_global_nm = (((kEnableHexTiling && (kWorldPassMode != 2i)) && !(kMobileFast)) && (_e4499.shadow_bias.z > 0.5f));
                                                                let _e4506 = v_uv0_1;
                                                                let _e4507 = draw;
                                                                nm_uv = (_e4506 * _e4507.tint.xy);
                                                                let _e4512 = dp1_quad;
                                                                nm_dp1_ = _e4512;
                                                                let _e4514 = dp2_quad;
                                                                nm_dp2_ = _e4514;
                                                                let _e4516 = uv0_dx_quad;
                                                                let _e4517 = draw;
                                                                nm_dx = (_e4516 * _e4517.tint.xy);
                                                                let _e4522 = uv0_dy_quad;
                                                                let _e4523 = draw;
                                                                nm_dy = (_e4522 * _e4523.tint.xy);
                                                                let _e4529 = hex_global_nm;
                                                                if _e4529 {
                                                                    {
                                                                        let _e4530 = use_hex;
                                                                        if _e4530 {
                                                                            {
                                                                                loop {
                                                                                    {
                                                                                        let _e4531 = hex_a;
                                                                                        let _e4533 = hex_a;
                                                                                        let _e4535 = hex_a;
                                                                                        let _e4537 = nm_dx;
                                                                                        let _e4538 = hex_rot_v(_e4535.cs1_, _e4537);
                                                                                        let _e4539 = hex_a;
                                                                                        let _e4541 = nm_dy;
                                                                                        let _e4542 = hex_rot_v(_e4539.cs1_, _e4541);
                                                                                        let _e4543 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4533.uv1_, _e4538, _e4542);
                                                                                        let _e4550 = hex_rot_t(_e4531.cs1_, ((_e4543.xy * 2f) - vec2(1f)));
                                                                                        _n1_ = _e4550;
                                                                                        let _e4552 = hex_a;
                                                                                        let _e4554 = hex_a;
                                                                                        let _e4556 = hex_a;
                                                                                        let _e4558 = nm_dx;
                                                                                        let _e4559 = hex_rot_v(_e4556.cs2_, _e4558);
                                                                                        let _e4560 = hex_a;
                                                                                        let _e4562 = nm_dy;
                                                                                        let _e4563 = hex_rot_v(_e4560.cs2_, _e4562);
                                                                                        let _e4564 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4554.uv2_, _e4559, _e4563);
                                                                                        let _e4571 = hex_rot_t(_e4552.cs2_, ((_e4564.xy * 2f) - vec2(1f)));
                                                                                        _n2_ = _e4571;
                                                                                        let _e4573 = hex_a;
                                                                                        let _e4575 = hex_a;
                                                                                        let _e4577 = hex_a;
                                                                                        let _e4579 = nm_dx;
                                                                                        let _e4580 = hex_rot_v(_e4577.cs3_, _e4579);
                                                                                        let _e4581 = hex_a;
                                                                                        let _e4583 = nm_dy;
                                                                                        let _e4584 = hex_rot_v(_e4581.cs3_, _e4583);
                                                                                        let _e4585 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4575.uv3_, _e4580, _e4584);
                                                                                        let _e4592 = hex_rot_t(_e4573.cs3_, ((_e4585.xy * 2f) - vec2(1f)));
                                                                                        _n3_ = _e4592;
                                                                                        let _e4594 = _n1_;
                                                                                        let _e4595 = hex_w_a;
                                                                                        let _e4598 = _n2_;
                                                                                        let _e4599 = hex_w_a;
                                                                                        let _e4603 = _n3_;
                                                                                        let _e4604 = hex_w_a;
                                                                                        nm_dxy = (((_e4594 * _e4595.x) + (_e4598 * _e4599.y)) + (_e4603 * _e4604.z));
                                                                                    }
                                                                                    if true {
                                                                                        break;
                                                                                    }
                                                                                }
                                                                                let _e4610 = hex_blend;
                                                                                if (_e4610 < 0.999f) {
                                                                                    {
                                                                                        let _e4613 = nm_uv;
                                                                                        let _e4614 = nm_dx;
                                                                                        let _e4615 = nm_dy;
                                                                                        let _e4616 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4613, _e4614, _e4615);
                                                                                        let _e4623 = nm_dxy;
                                                                                        let _e4624 = hex_blend;
                                                                                        nm_dxy = mix(((_e4616.xy * 2f) - vec2(1f)), _e4623, vec2(_e4624));
                                                                                    }
                                                                                }
                                                                            }
                                                                        } else {
                                                                            {
                                                                                let _e4627 = nm_uv;
                                                                                let _e4628 = nm_dx;
                                                                                let _e4629 = nm_dy;
                                                                                let _e4630 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4627, _e4628, _e4629);
                                                                                nm_dxy = ((_e4630.xy * 2f) - vec2(1f));
                                                                            }
                                                                        }
                                                                    }
                                                                } else {
                                                                    {
                                                                        let _e4637 = nm_uv;
                                                                        let _e4638 = nm_dx;
                                                                        let _e4639 = nm_dy;
                                                                        let _e4640 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4637, _e4638, _e4639);
                                                                        nm_dxy = ((_e4640.xy * 2f) - vec2(1f));
                                                                    }
                                                                }
                                                                let _e4647 = n_geom;
                                                                let _e4648 = nm_dp1_;
                                                                let _e4649 = nm_dp2_;
                                                                let _e4650 = nm_dx;
                                                                let _e4651 = nm_dy;
                                                                let _e4652 = nm_dxy;
                                                                let _e4653 = perturb_normal_dxy_dp_duv(_e4647, _e4648, _e4649, _e4650, _e4651, _e4652);
                                                                np = _e4653;
                                                                let _e4657 = spec_slot_is_norm_b;
                                                                let _e4658 = layer_b_w;
                                                                if (_e4657 && (_e4658 > 0.01f)) {
                                                                    {
                                                                        let _e4662 = uv0_dx_quad;
                                                                        let _e4663 = draw;
                                                                        sb_dx = (_e4662 * _e4663.tint.zw);
                                                                        let _e4668 = uv0_dy_quad;
                                                                        let _e4669 = draw;
                                                                        sb_dy = (_e4668 * _e4669.tint.zw);
                                                                        let _e4675 = hex_global_nm;
                                                                        let _e4676 = use_hex;
                                                                        if (_e4675 && _e4676) {
                                                                            {
                                                                                loop {
                                                                                    {
                                                                                        let _e4678 = hex_b;
                                                                                        let _e4680 = hex_b;
                                                                                        let _e4682 = hex_b;
                                                                                        let _e4684 = sb_dx;
                                                                                        let _e4685 = hex_rot_v(_e4682.cs1_, _e4684);
                                                                                        let _e4686 = hex_b;
                                                                                        let _e4688 = sb_dy;
                                                                                        let _e4689 = hex_rot_v(_e4686.cs1_, _e4688);
                                                                                        let _e4690 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4680.uv1_, _e4685, _e4689);
                                                                                        let _e4697 = hex_rot_t(_e4678.cs1_, ((_e4690.xy * 2f) - vec2(1f)));
                                                                                        _n1_1 = _e4697;
                                                                                        let _e4699 = hex_b;
                                                                                        let _e4701 = hex_b;
                                                                                        let _e4703 = hex_b;
                                                                                        let _e4705 = sb_dx;
                                                                                        let _e4706 = hex_rot_v(_e4703.cs2_, _e4705);
                                                                                        let _e4707 = hex_b;
                                                                                        let _e4709 = sb_dy;
                                                                                        let _e4710 = hex_rot_v(_e4707.cs2_, _e4709);
                                                                                        let _e4711 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4701.uv2_, _e4706, _e4710);
                                                                                        let _e4718 = hex_rot_t(_e4699.cs2_, ((_e4711.xy * 2f) - vec2(1f)));
                                                                                        _n2_1 = _e4718;
                                                                                        let _e4720 = hex_b;
                                                                                        let _e4722 = hex_b;
                                                                                        let _e4724 = hex_b;
                                                                                        let _e4726 = sb_dx;
                                                                                        let _e4727 = hex_rot_v(_e4724.cs3_, _e4726);
                                                                                        let _e4728 = hex_b;
                                                                                        let _e4730 = sb_dy;
                                                                                        let _e4731 = hex_rot_v(_e4728.cs3_, _e4730);
                                                                                        let _e4732 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4722.uv3_, _e4727, _e4731);
                                                                                        let _e4739 = hex_rot_t(_e4720.cs3_, ((_e4732.xy * 2f) - vec2(1f)));
                                                                                        _n3_1 = _e4739;
                                                                                        let _e4741 = _n1_1;
                                                                                        let _e4742 = hex_w_b;
                                                                                        let _e4745 = _n2_1;
                                                                                        let _e4746 = hex_w_b;
                                                                                        let _e4750 = _n3_1;
                                                                                        let _e4751 = hex_w_b;
                                                                                        nm_b_dxy = (((_e4741 * _e4742.x) + (_e4745 * _e4746.y)) + (_e4750 * _e4751.z));
                                                                                    }
                                                                                    if true {
                                                                                        break;
                                                                                    }
                                                                                }
                                                                                let _e4757 = hex_blend;
                                                                                if (_e4757 < 0.999f) {
                                                                                    {
                                                                                        let _e4760 = uv_b_saved;
                                                                                        let _e4761 = sb_dx;
                                                                                        let _e4762 = sb_dy;
                                                                                        let _e4763 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4760, _e4761, _e4762);
                                                                                        let _e4770 = nm_b_dxy;
                                                                                        let _e4771 = hex_blend;
                                                                                        nm_b_dxy = mix(((_e4763.xy * 2f) - vec2(1f)), _e4770, vec2(_e4771));
                                                                                    }
                                                                                }
                                                                            }
                                                                        } else {
                                                                            {
                                                                                let _e4774 = uv_b_saved;
                                                                                let _e4775 = sb_dx;
                                                                                let _e4776 = sb_dy;
                                                                                let _e4777 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4774, _e4775, _e4776);
                                                                                nm_b_dxy = ((_e4777.xy * 2f) - vec2(1f));
                                                                            }
                                                                        }
                                                                        let _e4784 = n_geom;
                                                                        let _e4785 = dp1_quad;
                                                                        let _e4786 = dp2_quad;
                                                                        let _e4787 = sb_dx;
                                                                        let _e4788 = sb_dy;
                                                                        let _e4789 = nm_b_dxy;
                                                                        let _e4790 = perturb_normal_dxy_dp_duv(_e4784, _e4785, _e4786, _e4787, _e4788, _e4789);
                                                                        np_b = _e4790;
                                                                        let _e4792 = np;
                                                                        np_h0_ = _e4792;
                                                                        let _e4794 = np_b;
                                                                        np_h1_ = _e4794;
                                                                        let _e4796 = np_h0_;
                                                                        let _e4797 = np_h1_;
                                                                        let _e4798 = layer_b_w;
                                                                        np_m = mix(_e4796, _e4797, vec3(_e4798));
                                                                        let _e4802 = np_m;
                                                                        let _e4803 = np_m;
                                                                        np_l2_ = dot(_e4802, _e4803);
                                                                        let _e4806 = np_l2_;
                                                                        if (_e4806 > 0.000001f) {
                                                                            let _e4809 = np_m;
                                                                            let _e4810 = np_l2_;
                                                                            local_79 = vec3<f32>((_e4809 * inverseSqrt(_e4810)));
                                                                        } else {
                                                                            let _e4814 = n_geom;
                                                                            local_79 = _e4814;
                                                                        }
                                                                        let _e4816 = local_79;
                                                                        np = _e4816;
                                                                    }
                                                                }
                                                                let _e4817 = spec_slot_is_norm_b;
                                                                let _e4819 = flags;
                                                                let _e4824 = layer_b_w;
                                                                let _e4827 = layer_c_w;
                                                                if ((!(_e4817) && ((_e4819 & kFlagRoad) != 0u)) && ((_e4824 > 0.01f) || (_e4827 > 0.01f))) {
                                                                    {
                                                                        let _e4832 = nm_strength;
                                                                        let _e4835 = layer_b_w;
                                                                        let _e4839 = layer_c_w;
                                                                        nm_strength = (_e4832 * (mix(1f, 0.58f, _e4835) * mix(1f, 0.45f, _e4839)));
                                                                    }
                                                                }
                                                                let _e4843 = n_geom;
                                                                n_h0_ = _e4843;
                                                                let _e4845 = np;
                                                                n_h1_ = _e4845;
                                                                let _e4847 = n_h0_;
                                                                let _e4848 = n_h1_;
                                                                let _e4849 = fade_nm;
                                                                let _e4850 = nm_strength;
                                                                n_m = mix(_e4847, _e4848, vec3((_e4849 * _e4850)));
                                                                let _e4855 = n_m;
                                                                let _e4856 = n_m;
                                                                n_l2_ = dot(_e4855, _e4856);
                                                                let _e4859 = n_l2_;
                                                                if (_e4859 > 0.000001f) {
                                                                    let _e4862 = n_m;
                                                                    let _e4863 = n_l2_;
                                                                    local_80 = vec3<f32>((_e4862 * inverseSqrt(_e4863)));
                                                                } else {
                                                                    let _e4867 = n_geom;
                                                                    local_80 = _e4867;
                                                                }
                                                                let _e4869 = local_80;
                                                                n_16 = _e4869;
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e4873 = flags;
                                                let _e4878 = spec_slot_is_norm_b;
                                                let _e4881 = flags;
                                                let _e4886 = flags;
                                                let _e4894 = flags;
                                                let _e4902 = flags;
                                                let _e4907 = eye_dist;
                                                has_real_spec = (((((!(kEnvProbe) && ((_e4873 & kFlagSpecMap) != 0u)) && !(_e4878)) && ((_e4881 & kFlagBillboard) == 0u)) && !(((kMobileFast && ((_e4886 & 12u) != 0u)) && ((_e4894 & kFlagNormalMap) != 0u)))) && ((!(kMobileFast) || ((_e4902 & kFlagRoad) != 0u)) || (_e4907 < 48f)));
                                                let _e4913 = has_real_spec;
                                                if _e4913 {
                                                    {
                                                        let _e4914 = v_uv0_1;
                                                        let _e4915 = draw;
                                                        sp_uv = (_e4914 * _e4915.tint.xy);
                                                        let _e4920 = uv0_dx_quad;
                                                        let _e4921 = draw;
                                                        sp_dx = (_e4920 * _e4921.tint.xy);
                                                        let _e4926 = uv0_dy_quad;
                                                        let _e4927 = draw;
                                                        sp_dy = (_e4926 * _e4927.tint.xy);
                                                        let _e4935 = frame;
                                                        let _e4941 = use_hex;
                                                        if (((kEnableHexTiling && !(kMobileFast)) && (_e4935.shadow_bias.z > 0.5f)) && _e4941) {
                                                            {
                                                                loop {
                                                                    {
                                                                        let _e4943 = hex_a;
                                                                        let _e4945 = hex_a;
                                                                        let _e4947 = sp_dx;
                                                                        let _e4948 = hex_rot_v(_e4945.cs1_, _e4947);
                                                                        let _e4949 = hex_a;
                                                                        let _e4951 = sp_dy;
                                                                        let _e4952 = hex_rot_v(_e4949.cs1_, _e4951);
                                                                        let _e4953 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4943.uv1_, _e4948, _e4952);
                                                                        _s1_ = _e4953;
                                                                        let _e4955 = hex_a;
                                                                        let _e4957 = hex_a;
                                                                        let _e4959 = sp_dx;
                                                                        let _e4960 = hex_rot_v(_e4957.cs2_, _e4959);
                                                                        let _e4961 = hex_a;
                                                                        let _e4963 = sp_dy;
                                                                        let _e4964 = hex_rot_v(_e4961.cs2_, _e4963);
                                                                        let _e4965 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4955.uv2_, _e4960, _e4964);
                                                                        _s2_ = _e4965;
                                                                        let _e4967 = hex_a;
                                                                        let _e4969 = hex_a;
                                                                        let _e4971 = sp_dx;
                                                                        let _e4972 = hex_rot_v(_e4969.cs3_, _e4971);
                                                                        let _e4973 = hex_a;
                                                                        let _e4975 = sp_dy;
                                                                        let _e4976 = hex_rot_v(_e4973.cs3_, _e4975);
                                                                        let _e4977 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4967.uv3_, _e4972, _e4976);
                                                                        _s3_ = _e4977;
                                                                        let _e4979 = _s1_;
                                                                        let _e4980 = hex_w_a;
                                                                        let _e4983 = _s2_;
                                                                        let _e4984 = hex_w_a;
                                                                        let _e4988 = _s3_;
                                                                        let _e4989 = hex_w_a;
                                                                        sp_sample = (((_e4979 * _e4980.x) + (_e4983 * _e4984.y)) + (_e4988 * _e4989.z));
                                                                    }
                                                                    if true {
                                                                        break;
                                                                    }
                                                                }
                                                                let _e4995 = hex_blend;
                                                                if (_e4995 < 0.999f) {
                                                                    {
                                                                        let _e4998 = sp_uv;
                                                                        let _e4999 = sp_dx;
                                                                        let _e5000 = sp_dy;
                                                                        let _e5001 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4998, _e4999, _e5000);
                                                                        let _e5002 = sp_sample;
                                                                        let _e5003 = hex_blend;
                                                                        sp_sample = mix(_e5001, _e5002, vec4(_e5003));
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e5006 = sp_uv;
                                                                let _e5007 = sp_dx;
                                                                let _e5008 = sp_dy;
                                                                let _e5009 = textureSampleGrad(spec_map_tex, spec_map_smp, _e5006, _e5007, _e5008);
                                                                sp_sample = _e5009;
                                                            }
                                                        }
                                                        let _e5010 = sp_sample;
                                                        spec_mask = dot(_e5010.xyz, vec3(0.3333f));
                                                    }
                                                }
                                                let _e5021 = flags;
                                                if ((_e5021 & 1097776u) == 0u) {
                                                    {
                                                        let _e5034 = draw;
                                                        lmp = unpack2x16float(bitcast<u32>(_e5034.params.w));
                                                        let _e5040 = lmp;
                                                        let _e5045 = lmp;
                                                        if ((_e5040.y < -0.01f) && (_e5045.y >= -4.5f)) {
                                                            {
                                                                let _e5051 = lmp;
                                                                refl_strength = -(_e5051.y);
                                                                let _e5054 = flags;
                                                                let _e5058 = lmp;
                                                                let _e5063 = lmp;
                                                                if ((((_e5054 & kFlagLightMap) != 0u) && (_e5058.x > 0.01f)) && (_e5063.x <= 6f)) {
                                                                    let _e5068 = lmp;
                                                                    lm_scale = _e5068.x;
                                                                }
                                                            }
                                                        } else {
                                                            let _e5070 = flags;
                                                            let _e5074 = lmp;
                                                            let _e5079 = lmp;
                                                            if ((((_e5070 & kFlagLightMap) != 0u) && (_e5074.x > 0.01f)) && (_e5079.x <= 6f)) {
                                                                {
                                                                    let _e5084 = lmp;
                                                                    lm_scale = _e5084.x;
                                                                    let _e5086 = lmp;
                                                                    let _e5090 = lmp;
                                                                    if ((_e5086.y >= 0f) && (_e5090.y <= 0.5f)) {
                                                                        let _e5095 = lmp;
                                                                        ao_floor = _e5095.y;
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e5099 = flags;
                                                let _e5103 = flags;
                                                if (((_e5099 & kFlagAoMap) != 0u) && ((_e5103 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e5108 = ao_floor;
                                                        let _e5110 = ao_floor;
                                                        let _e5112 = v_uv2_1;
                                                        let _e5113 = textureSample(ao_map_tex, ao_map_smp, _e5112);
                                                        ao = (_e5108 + ((1f - _e5110) * _e5113.y));
                                                    }
                                                }
                                                let _e5117 = n_16;
                                                let _e5118 = sun_8;
                                                ndl = max(dot(_e5117, _e5118), 0f);
                                                let _e5125 = flags;
                                                is_bb_shadow = ((_e5125 & kFlagBillboard) != 0u);
                                                let _e5130 = flags;
                                                let _e5134 = flags;
                                                is_flag_cloth = (((_e5130 & kFlagAnimFlag) != 0u) && ((_e5134 & kFlagGrass) == 0u));
                                                let _e5140 = is_bb_shadow;
                                                let _e5141 = flags;
                                                is_fol_soft = (_e5140 || ((_e5141 & kFlagAnimFlag) != 0u));
                                                let _e5149 = frame;
                                                if ((kMobileFast && !(kThreeCascades)) && (_e5149.shadow.w <= 1.5f)) {
                                                    local_81 = 240f;
                                                } else {
                                                    local_81 = 420f;
                                                }
                                                let _e5158 = local_81;
                                                sh_dist_lim = _e5158;
                                                let _e5160 = shadow_scale;
                                                let _e5163 = is_bb_shadow;
                                                let _e5164 = ndl;
                                                let _e5171 = eye_dist;
                                                let _e5172 = sh_dist_lim;
                                                if (((_e5160 > 0.001f) && (_e5163 || (_e5164 > 0f))) && ((!(kMobileFast) || kThreeCascades) || (_e5171 < _e5172))) {
                                                    {
                                                        let _e5176 = is_flag_cloth;
                                                        if _e5176 {
                                                            let _e5177 = v_position_1;
                                                            let _e5178 = up_10;
                                                            let _e5182 = sun_8;
                                                            local_82 = ((_e5177 + (_e5178 * 0.35f)) + (_e5182 * 0.25f));
                                                        } else {
                                                            let _e5186 = v_position_1;
                                                            local_82 = _e5186;
                                                        }
                                                        let _e5188 = local_82;
                                                        sh_pos = _e5188;
                                                        let _e5190 = sh_pos;
                                                        let _e5191 = is_bb_shadow;
                                                        let _e5192 = is_flag_cloth;
                                                        if (_e5191 || _e5192) {
                                                            let _e5194 = up_10;
                                                            local_83 = _e5194;
                                                        } else {
                                                            let _e5195 = n_geom;
                                                            local_83 = _e5195;
                                                        }
                                                        let _e5197 = local_83;
                                                        let _e5198 = is_bb_shadow;
                                                        let _e5200 = is_flag_cloth;
                                                        let _e5203 = blend_2;
                                                        let _e5208 = blend_2;
                                                        let _e5211 = is_bb_shadow;
                                                        let _e5213 = is_flag_cloth;
                                                        let _e5215 = eye_dist;
                                                        let _e5220 = sun_shadow(_e5190, _e5197, ((!(_e5198) && !(_e5200)) && (_e5203 != kCoverage)), (((((kWorldPassMode == 2i) || (_e5208 == kCoverage)) || _e5211) || _e5213) || (kMobileFast && (_e5215 > 24f))));
                                                        s_val = _e5220;
                                                        let _e5222 = is_flag_cloth;
                                                        if _e5222 {
                                                            let _e5225 = s_val;
                                                            local_85 = mix(0.62f, 1f, _e5225);
                                                        } else {
                                                            let _e5227 = is_fol_soft;
                                                            if _e5227 {
                                                                let _e5230 = s_val;
                                                                local_84 = mix(0.38f, 1f, _e5230);
                                                            } else {
                                                                let _e5232 = s_val;
                                                                local_84 = _e5232;
                                                            }
                                                            let _e5234 = local_84;
                                                            local_85 = _e5234;
                                                        }
                                                        let _e5236 = local_85;
                                                        raw_shade = _e5236;
                                                    }
                                                }
                                                let _e5238 = raw_shade;
                                                let _e5239 = shadow_scale;
                                                shade = mix(1f, _e5238, _e5239);
                                                let _e5242 = frame;
                                                if (_e5242.sun_color.w >= 0f) {
                                                    let _e5247 = frame;
                                                    local_86 = max(_e5247.car_light_top.w, 0.01f);
                                                } else {
                                                    local_86 = 1f;
                                                }
                                                let _e5254 = local_86;
                                                ibl_amb = _e5254;
                                                let _e5256 = flags;
                                                let _e5265 = flags;
                                                is_prop_pix = (((_e5256 & 896u) != 0u) && ((_e5265 & kFlagBillboard) == 0u));
                                                let _e5271 = is_fol_soft;
                                                let _e5272 = flags;
                                                let _e5277 = is_flag_cloth;
                                                is_veg_pix = ((_e5271 || ((_e5272 & kFlagGrass) != 0u)) && !(_e5277));
                                                let _e5281 = frame;
                                                if (_e5281.ground_color.w >= -0.5f) {
                                                    local_87 = 1f;
                                                } else {
                                                    local_87 = 0f;
                                                }
                                                let _e5290 = local_87;
                                                let _e5294 = up_10;
                                                let _e5295 = sun_8;
                                                let _e5300 = frame;
                                                day_bounce = ((_e5290 * smoothstep(-0.02f, 0.18f, dot(_e5294, _e5295))) * (1f - clamp(_e5300.sky_color.w, 0f, 1f)));
                                                let _e5309 = is_veg_pix;
                                                if _e5309 {
                                                    local_89 = 1.38f;
                                                } else {
                                                    let _e5311 = is_prop_pix;
                                                    if _e5311 {
                                                        local_88 = 1.28f;
                                                    } else {
                                                        local_88 = 1.22f;
                                                    }
                                                    let _e5315 = local_88;
                                                    local_89 = _e5315;
                                                }
                                                let _e5317 = local_89;
                                                amb_day_gain = _e5317;
                                                let _e5319 = is_prop_pix;
                                                let _e5320 = is_veg_pix;
                                                if (_e5319 || _e5320) {
                                                    let _e5323 = sky_col;
                                                    let _e5326 = gnd_col;
                                                    local_90 = ((0.72f * _e5323) + (0.28f * _e5326));
                                                } else {
                                                    let _e5329 = gnd_col;
                                                    let _e5330 = sky_col;
                                                    let _e5333 = n_16;
                                                    let _e5334 = up_10;
                                                    local_90 = mix(_e5329, _e5330, vec3((0.5f + (0.5f * dot(_e5333, _e5334)))));
                                                }
                                                let _e5341 = local_90;
                                                let _e5343 = amb_day_gain;
                                                let _e5344 = day_bounce;
                                                hemi_amb = (_e5341 * mix(1f, _e5343, _e5344));
                                                let _e5348 = draw;
                                                let _e5351 = draw;
                                                emissive_force = clamp(((_e5348.params.z - floor((_e5351.params.z + 0.01f))) / 0.45f), 0f, 1f);
                                                let _e5364 = flags;
                                                has_lm = ((_e5364 & kFlagLightMap) != 0u);
                                                let _e5369 = flags;
                                                has_em = ((_e5369 & kFlagEmissiveMap) != 0u);
                                                let _e5377 = has_lm;
                                                if _e5377 {
                                                    {
                                                        let _e5378 = frame;
                                                        let _e5381 = emissive_force;
                                                        lm_gain = max(_e5378.sky_color.w, _e5381);
                                                        let _e5384 = lm_gain;
                                                        if (_e5384 > 0.002f) {
                                                            {
                                                                let _e5387 = v_uv2_1;
                                                                let _e5388 = sample_light_map_clamp(_e5387);
                                                                let _e5390 = lm_gain;
                                                                let _e5391 = lm_scale;
                                                                lm_irrad = (_e5388.xyz * (_e5390 * _e5391));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e5394 = blend_2;
                                                let _e5396 = flags;
                                                let _e5406 = flags;
                                                is_terrain_or_road = (((_e5394 == kOpaque) && ((_e5396 & 1048588u) != 0u)) && ((_e5406 & 229424u) == 0u));
                                                let _e5421 = is_terrain_or_road;
                                                let _e5422 = v_colour_1;
                                                if (_e5421 && (_e5422.w < 0.995f)) {
                                                    let _e5427 = v_colour_1;
                                                    let _e5429 = v_colour_1;
                                                    local_91 = (_e5427.w * _e5429.w);
                                                } else {
                                                    local_91 = 1f;
                                                }
                                                let _e5434 = local_91;
                                                vcol_a_dark = _e5434;
                                                let _e5436 = t_1;
                                                let _e5438 = vcol_a_dark;
                                                albedo_shaded = (_e5436.xyz * _e5438);
                                                let _e5441 = is_prop_pix;
                                                let _e5443 = is_fol_soft;
                                                let _e5446 = shadow_scale;
                                                if ((!(_e5441) && !(_e5443)) && (_e5446 > 0.001f)) {
                                                    let _e5451 = shade;
                                                    let _e5453 = shadow_scale;
                                                    let _e5455 = shadow_ambient_tint(((1f - _e5451) * _e5453));
                                                    local_92 = _e5455;
                                                } else {
                                                    local_92 = vec3(1f);
                                                }
                                                let _e5459 = local_92;
                                                sh_amb_mod = _e5459;
                                                let _e5461 = is_veg_pix;
                                                if _e5461 {
                                                    let _e5462 = ndl;
                                                    let _e5463 = n_16;
                                                    let _e5464 = sun_8;
                                                    local_93 = mix(_e5462, clamp(((dot(_e5463, _e5464) * 0.55f) + 0.45f), 0f, 1f), 0.65f);
                                                } else {
                                                    let _e5475 = ndl;
                                                    local_93 = _e5475;
                                                }
                                                let _e5477 = local_93;
                                                ndl_eff = _e5477;
                                                let _e5479 = sun_col;
                                                let _e5482 = day_bounce;
                                                let _e5485 = ndl_eff;
                                                let _e5487 = shade;
                                                let _e5489 = hemi_amb;
                                                let _e5490 = sh_amb_mod;
                                                let _e5493 = ao;
                                                let _e5495 = lm_irrad;
                                                light = ((((((_e5479 * mix(1f, 1.18f, _e5482)) * _e5485) * _e5487) + (_e5489 * _e5490)) * _e5493) + _e5495);
                                                let _e5498 = albedo_shaded;
                                                let _e5499 = light;
                                                let _e5501 = draw;
                                                colour_4 = ((_e5498 * _e5499) * _e5501.up.w);
                                                let _e5506 = flags;
                                                is_tree_foliage = ((_e5506 & 393216u) == 393216u);
                                                let _e5516 = flags;
                                                let _e5523 = is_tree_foliage;
                                                is_foliage_sss = (((_e5516 & 262176u) != 0u) || _e5523);
                                                let _e5526 = is_foliage_sss;
                                                if _e5526 {
                                                    {
                                                        let _e5527 = up_10;
                                                        let _e5528 = sun_8;
                                                        sun_elev_fol = clamp(dot(_e5527, _e5528), 0f, 1f);
                                                        let _e5536 = sun_elev_fol;
                                                        sss_vis = smoothstep(0.02f, 0.22f, _e5536);
                                                        let _e5539 = sss_vis;
                                                        if (_e5539 > 0.001f) {
                                                            {
                                                                let _e5542 = view;
                                                                let _e5543 = sun_8;
                                                                bs_d = clamp(dot(_e5542, -(_e5543)), 0f, 1f);
                                                                if kMobileFast {
                                                                    let _e5550 = bs_d;
                                                                    let _e5551 = bs_d;
                                                                    local_94 = (_e5550 * _e5551);
                                                                } else {
                                                                    let _e5553 = bs_d;
                                                                    local_94 = pow(_e5553, 1.8f);
                                                                }
                                                                let _e5557 = local_94;
                                                                back_scatter = _e5557;
                                                                let _e5559 = n_16;
                                                                let _e5561 = sun_8;
                                                                rim_wrap = clamp(((dot(-(_e5559), _e5561) * 0.5f) + 0.5f), 0f, 1f);
                                                                let _e5571 = flags;
                                                                if ((_e5571 & kFlagBillboard) != 0u) {
                                                                    local_95 = 0.92f;
                                                                } else {
                                                                    local_95 = 1.02f;
                                                                }
                                                                let _e5578 = local_95;
                                                                let _e5579 = sss_vis;
                                                                sss_gain = (_e5578 * _e5579);
                                                                let _e5582 = t_1;
                                                                let _e5588 = frame;
                                                                let _e5593 = sun_col;
                                                                let _e5595 = back_scatter;
                                                                let _e5598 = rim_wrap;
                                                                let _e5605 = shade;
                                                                let _e5608 = sss_gain;
                                                                let _e5610 = ao;
                                                                fol_sss = ((((((_e5582.xyz * (vec3<f32>(1.28f, 1.1f, 0.76f) * _e5588.mat_foliage_water.xyz)) * _e5593) * ((_e5595 * 0.58f) + (_e5598 * 0.42f))) * mix(0.6f, 1f, _e5605)) * _e5608) * _e5610);
                                                                let _e5613 = colour_4;
                                                                let _e5614 = fol_sss;
                                                                let _e5615 = draw;
                                                                colour_4 = (_e5613 + (_e5614 * _e5615.up.w));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e5628 = flags;
                                                let _e5633 = flags;
                                                is_road_pix = (((kWorldPassMode != 2i) && ((_e5628 & kFlagRoad) != 0u)) && ((_e5633 & kFlagBillboard) == 0u));
                                                let _e5639 = is_road_pix;
                                                if _e5639 {
                                                    {
                                                        let _e5641 = t_1;
                                                        inv_b = (1f / max(_e5641.z, 0.02f));
                                                        let _e5647 = t_1;
                                                        let _e5649 = inv_b;
                                                        rb_ratio = (_e5647.x * _e5649);
                                                        let _e5652 = t_1;
                                                        let _e5654 = inv_b;
                                                        gb_ratio = (_e5652.y * _e5654);
                                                        let _e5657 = t_1;
                                                        let _e5659 = t_1;
                                                        rg_ratio = (_e5657.x / max(_e5659.y, 0.02f));
                                                        let _e5667 = rb_ratio;
                                                        let _e5671 = gb_ratio;
                                                        let _e5677 = rg_ratio;
                                                        ochre_mask = ((smoothstep(1.3f, 1.85f, _e5667) * smoothstep(1.1f, 1.42f, _e5671)) * (1f - smoothstep(1.75f, 2.35f, _e5677)));
                                                        let _e5682 = has_real_spec;
                                                        if _e5682 {
                                                            let _e5683 = ochre_mask;
                                                            local_96 = (_e5683 * 0.78f);
                                                        } else {
                                                            let _e5686 = ochre_mask;
                                                            local_96 = _e5686;
                                                        }
                                                        let _e5688 = local_96;
                                                        dirt_road = _e5688;
                                                        let _e5692 = dirt_road;
                                                        road_asphalt_w = (1f - (0.86f * _e5692));
                                                        let _e5698 = layer_b_w;
                                                        let _e5702 = layer_c_w;
                                                        let _e5705 = road_asphalt_w;
                                                        road_layer_spec = ((mix(1f, 0.4f, _e5698) * mix(1f, 0.26f, _e5702)) * _e5705);
                                                        let _e5709 = layer_b_w;
                                                        let _e5713 = layer_c_w;
                                                        let _e5718 = dirt_road;
                                                        road_layer_gloss = ((mix(1f, 0.34f, _e5709) * mix(1f, 0.22f, _e5713)) * mix(1f, 0.25f, _e5718));
                                                        if kEnableSsr {
                                                            let _e5723 = spec_mask;
                                                            let _e5726 = road_spec_mod;
                                                            let _e5728 = road_layer_spec;
                                                            surf_gloss = clamp((((0.18f + (0.24f * _e5723)) * _e5726) * _e5728), 0.02f, 0.44f);
                                                        }
                                                        let _e5736 = up_10;
                                                        let _e5737 = sun_8;
                                                        let _e5741 = frame;
                                                        road_day = (smoothstep(-0.04f, 0.16f, dot(_e5736, _e5737)) * (1f - clamp(_e5741.sky_color.w, 0f, 1f)));
                                                        let _e5750 = road_day;
                                                        if (_e5750 > 0.001f) {
                                                            {
                                                                let _e5753 = n_16;
                                                                let _e5754 = view;
                                                                nv_road = clamp(dot(_e5753, _e5754), 0f, 1f);
                                                                let _e5760 = view;
                                                                let _e5762 = n_16;
                                                                road_refl_dir = reflect(-(_e5760), _e5762);
                                                                let _e5765 = road_refl_dir;
                                                                let _e5766 = sun_8;
                                                                rs_dot = max(dot(_e5765, _e5766), 0f);
                                                                let _e5771 = rs_dot;
                                                                let _e5772 = rs_dot;
                                                                rs2_ = (_e5771 * _e5772);
                                                                if kMobileFast {
                                                                    let _e5775 = rs2_;
                                                                    let _e5776 = rs2_;
                                                                    local_97 = (_e5775 * _e5776);
                                                                } else {
                                                                    let _e5778 = rs_dot;
                                                                    local_97 = pow(_e5778, 4.5f);
                                                                }
                                                                let _e5782 = local_97;
                                                                road_sun_align = _e5782;
                                                                let _e5784 = gnd_col;
                                                                let _e5785 = sky_col;
                                                                let _e5789 = ibl_amb;
                                                                let _e5793 = frame;
                                                                let _e5799 = frame;
                                                                let _e5804 = sun_col;
                                                                let _e5808 = road_sun_align;
                                                                road_env_col = mix((((mix(_e5784, _e5785, vec3(0.58f)) * _e5789) * 1.05f) + (_e5793.fog_color.xyz * 0.2f)), max((_e5799.fog_scatter.xyz * 1.35f), (_e5804 * 0.85f)), vec3(_e5808));
                                                                let _e5813 = nv_road;
                                                                omv_rd = (1f - _e5813);
                                                                let _e5816 = omv_rd;
                                                                let _e5817 = omv_rd;
                                                                omv_rd2_ = (_e5816 * _e5817);
                                                                let _e5822 = omv_rd2_;
                                                                let _e5823 = omv_rd2_;
                                                                let _e5827 = road_layer_spec;
                                                                let _e5829 = road_spec_mod;
                                                                let _e5833 = shade;
                                                                let _e5836 = ao;
                                                                let _e5838 = road_day;
                                                                road_env_fres = ((((((0.02f + (0.13f * (_e5822 * _e5823))) * _e5827) * _e5829) * mix(0.2f, 1f, _e5833)) * _e5836) * _e5838);
                                                                let _e5841 = colour_4;
                                                                let _e5842 = road_env_col;
                                                                let _e5843 = road_env_fres;
                                                                let _e5845 = draw;
                                                                colour_4 = (_e5841 + ((_e5842 * _e5843) * _e5845.up.w));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e5854 = refl_strength;
                                                let _e5858 = flags;
                                                if (((kWorldPassMode != 2i) && (_e5854 > 0.01f)) && ((_e5858 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e5865 = spec_mask;
                                                        refl_mask = mix(0.75f, 1f, sqrt(clamp(_e5865, 0f, 1f)));
                                                        let _e5871 = is_road_pix;
                                                        if (kEnableSsr && !(_e5871)) {
                                                            let _e5876 = refl_mask;
                                                            surf_gloss = clamp((0.32f + (0.36f * _e5876)), 0.3f, 0.68f);
                                                        }
                                                        let _e5882 = n_16;
                                                        let _e5883 = view;
                                                        nv_r = clamp(dot(_e5882, _e5883), 0f, 1f);
                                                        let _e5889 = view;
                                                        let _e5891 = n_16;
                                                        r_dir_1 = reflect(-(_e5889), _e5891);
                                                        let _e5894 = r_dir_1;
                                                        let _e5895 = up_10;
                                                        r_up_1 = dot(_e5894, _e5895);
                                                        let _e5898 = r_up_1;
                                                        if (_e5898 < 0.04f) {
                                                            let _e5901 = r_dir_1;
                                                            let _e5902 = up_10;
                                                            let _e5904 = r_up_1;
                                                            r_dir_1 = normalize((_e5901 + (_e5902 * (0.04f - _e5904))));
                                                        }
                                                        let _e5911 = refl_strength;
                                                        let _e5918 = geom_spec_var;
                                                        refl_mip = clamp((mix(2.5f, 1.2f, clamp((_e5911 * 0.45f), 0f, 1f)) + (f32(_e5918) * 8f)), 0f, 5f);
                                                        let _e5927 = frame;
                                                        let _e5933 = eye_dist;
                                                        if ((_e5927.shadow_far_bias.z > 0.5f) && (!(kMobileFast) || (_e5933 < 120f))) {
                                                            let _e5938 = r_dir_1;
                                                            let _e5939 = render_to_game_dir(_e5938);
                                                            let _e5940 = refl_mip;
                                                            let _e5941 = textureSampleLevel(environment_tex, environment_smp, _e5939, _e5940);
                                                            let _e5944 = sanitize_hdr(_e5941.xyz, 32f);
                                                            local_98 = _e5944;
                                                        } else {
                                                            let _e5945 = gnd_col;
                                                            let _e5946 = sky_col;
                                                            let _e5950 = r_dir_1;
                                                            let _e5951 = up_10;
                                                            let _e5956 = ibl_amb;
                                                            local_98 = (mix(_e5945, _e5946, vec3(smoothstep(-0.08f, 0.35f, dot(_e5950, _e5951)))) * _e5956);
                                                        }
                                                        let _e5959 = local_98;
                                                        env_refl = _e5959;
                                                        let _e5961 = n_16;
                                                        let _e5962 = up_10;
                                                        up_fac = clamp(((dot(_e5961, _e5962) * 0.5f) + 0.5f), 0f, 1f);
                                                        let _e5972 = gnd_col;
                                                        let _e5973 = sky_col;
                                                        let _e5976 = up_fac;
                                                        let _e5981 = ibl_amb;
                                                        bounce_floor = ((mix(_e5972, _e5973, vec3((0.25f + (0.55f * _e5976)))) * _e5981) * 0.72f);
                                                        let _e5986 = env_refl;
                                                        let _e5987 = bounce_floor;
                                                        env_refl = max(_e5986, _e5987);
                                                        let _e5990 = nv_r;
                                                        omv_r = (1f - _e5990);
                                                        let _e5995 = omv_r;
                                                        let _e5996 = omv_r;
                                                        let _e5998 = omv_r;
                                                        let _e6002 = refl_mask;
                                                        let _e6004 = refl_strength;
                                                        fres_refl = (((0.15f + (0.65f * ((_e5995 * _e5996) * _e5998))) * _e6002) * clamp((_e6004 * 0.42f), 0.18f, 0.88f));
                                                        let _e6012 = hemi_amb;
                                                        let _e6015 = up_fac;
                                                        let _e6019 = refl_mask;
                                                        satin_sheen = ((_e6012 * (0.07f + (0.08f * _e6015))) * _e6019);
                                                        let _e6022 = colour_4;
                                                        let _e6023 = env_refl;
                                                        let _e6024 = fres_refl;
                                                        let _e6028 = shade;
                                                        let _e6031 = satin_sheen;
                                                        let _e6033 = ao;
                                                        let _e6035 = draw;
                                                        colour_4 = (_e6022 + (((((_e6023 * _e6024) * mix(0.62f, 1f, _e6028)) + _e6031) * _e6033) * _e6035.up.w));
                                                    }
                                                }
                                                let _e6040 = ndl;
                                                let _e6043 = flags;
                                                if ((_e6040 > 0f) && ((_e6043 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e6048 = n_16;
                                                        n_hp = _e6048;
                                                        let _e6050 = view;
                                                        v_hp = _e6050;
                                                        let _e6052 = sun_8;
                                                        s_hp = _e6052;
                                                        let _e6054 = v_hp;
                                                        let _e6055 = s_hp;
                                                        let _e6056 = safe_half_vec(_e6054, _e6055);
                                                        h_v = _e6056;
                                                        let _e6058 = n_hp;
                                                        let _e6059 = v_hp;
                                                        nv_s = clamp(dot(_e6058, _e6059), 0f, 1f);
                                                        let _e6066 = nv_s;
                                                        omv_s = (1f - _e6066);
                                                        let _e6069 = omv_s;
                                                        let _e6070 = omv_s;
                                                        omv_s2_ = (_e6069 * _e6070);
                                                        let _e6073 = is_road_pix;
                                                        if _e6073 {
                                                            {
                                                                let _e6074 = frame;
                                                                if (_e6074.track_road_rotor.x > 0.01f) {
                                                                    let _e6079 = frame;
                                                                    local_99 = _e6079.track_road_rotor.x;
                                                                } else {
                                                                    local_99 = 0.6f;
                                                                }
                                                                let _e6084 = local_99;
                                                                road_spec_scale = _e6084;
                                                                let _e6086 = frame;
                                                                if (_e6086.track_road_rotor.y >= 4f) {
                                                                    let _e6091 = frame;
                                                                    local_100 = _e6091.track_road_rotor.y;
                                                                } else {
                                                                    local_100 = 24f;
                                                                }
                                                                let _e6096 = local_100;
                                                                road_gloss = _e6096;
                                                                let _e6098 = flags;
                                                                if ((_e6098 & 16400u) == 0u) {
                                                                    {
                                                                        let _e6105 = draw;
                                                                        rp = unpack2x16float(bitcast<u32>(_e6105.params.w));
                                                                        let _e6111 = rp;
                                                                        let _e6115 = rp;
                                                                        let _e6120 = rp;
                                                                        let _e6125 = rp;
                                                                        if ((((_e6111.x > 0.01f) && (_e6115.x <= 4f)) && (_e6120.y >= 4f)) && (_e6125.y <= 256f)) {
                                                                            {
                                                                                let _e6130 = rp;
                                                                                road_spec_scale = _e6130.x;
                                                                                let _e6132 = rp;
                                                                                road_gloss = _e6132.y;
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                                let _e6134 = road_spec_scale;
                                                                let _e6135 = frame;
                                                                road_spec_scale = (_e6134 * clamp(_e6135.track_road_rotor.z, 0.1f, 3f));
                                                                if kMobileFast {
                                                                    local_101 = 48f;
                                                                } else {
                                                                    local_101 = 96f;
                                                                }
                                                                let _e6145 = local_101;
                                                                let _e6147 = eye_dist;
                                                                aa_gloss_cap = mix(_e6145, 18f, clamp((_e6147 / 90f), 0f, 1f));
                                                                let _e6155 = road_gloss;
                                                                let _e6156 = road_layer_gloss;
                                                                let _e6160 = aa_gloss_cap;
                                                                eff_gloss_raw = min(max((_e6155 * _e6156), 6f), _e6160);
                                                                let _e6163 = eff_gloss_raw;
                                                                let _e6164 = geom_spec_var;
                                                                let _e6165 = spec_aa_power(_e6163, _e6164);
                                                                eff_gloss = _e6165;
                                                                let _e6167 = eff_gloss;
                                                                let _e6170 = eff_gloss_raw;
                                                                road_aa_e = clamp(((_e6167 + 2f) / (_e6170 + 2f)), 0.35f, 1f);
                                                                if kMobileFast {
                                                                    let _e6180 = omv_s2_;
                                                                    let _e6181 = omv_s2_;
                                                                    local_102 = (_e6180 * _e6181);
                                                                } else {
                                                                    let _e6183 = omv_s;
                                                                    local_102 = pow(_e6183, 3.5f);
                                                                }
                                                                let _e6187 = local_102;
                                                                fres_r = (0.05f + (0.42f * _e6187));
                                                                let _e6191 = n_hp;
                                                                let _e6192 = h_v;
                                                                nh_r = clamp(dot(_e6191, _e6192), 0f, 1f);
                                                                let _e6198 = nh_r;
                                                                let _e6199 = nh_r;
                                                                nh_r2_ = (_e6198 * _e6199);
                                                                let _e6204 = ndl;
                                                                let _e6208 = ndl;
                                                                road_sun_vis = (smoothstep(0f, 0.14f, _e6204) * mix(0.55f, 1f, _e6208));
                                                                if kMobileFast {
                                                                    let _e6212 = nh_r2_;
                                                                    let _e6213 = nh_r2_;
                                                                    local_103 = (_e6212 * _e6213);
                                                                } else {
                                                                    let _e6215 = nh_r;
                                                                    let _e6216 = eff_gloss;
                                                                    let _e6221 = safe_spec_pow(_e6215, max((_e6216 * 0.18f), 3.5f));
                                                                    local_103 = _e6221;
                                                                }
                                                                let _e6223 = local_103;
                                                                broad_spec = _e6223;
                                                                let _e6225 = nh_r;
                                                                let _e6226 = eff_gloss;
                                                                let _e6227 = safe_spec_pow(_e6225, _e6226);
                                                                let _e6229 = road_aa_e;
                                                                let _e6232 = broad_spec;
                                                                let _e6236 = road_spec_scale;
                                                                let _e6240 = road_layer_spec;
                                                                let _e6242 = fres_r;
                                                                let _e6244 = spec_mask;
                                                                let _e6246 = road_spec_mod;
                                                                let _e6248 = road_sun_vis;
                                                                let _e6250 = shade;
                                                                spec_r = (((((((((_e6227 * (0.68f * _e6229)) + (_e6232 * 0.26f)) * (_e6236 / 0.72f)) * _e6240) * _e6242) * _e6244) * _e6246) * _e6248) * _e6250);
                                                                let _e6253 = spec_r;
                                                                if kMobileFast {
                                                                    local_104 = 1.15f;
                                                                } else {
                                                                    local_104 = 2.2f;
                                                                }
                                                                let _e6257 = local_104;
                                                                spec_r = min(_e6253, _e6257);
                                                                let _e6259 = colour_4;
                                                                let _e6260 = sun_col;
                                                                let _e6261 = spec_r;
                                                                let _e6264 = draw;
                                                                colour_4 = (_e6259 + ((_e6260 * f32(_e6261)) * _e6264.up.w));
                                                            }
                                                        } else {
                                                            let _e6271 = refl_strength;
                                                            if ((kWorldPassMode != 2i) && (_e6271 > 0.01f)) {
                                                                {
                                                                    let _e6275 = n_hp;
                                                                    let _e6276 = h_v;
                                                                    nh_g = clamp(dot(_e6275, _e6276), 0f, 1f);
                                                                    let _e6284 = omv_s2_;
                                                                    let _e6285 = omv_s;
                                                                    fres_g = (0.14f + (0.48f * (_e6284 * _e6285)));
                                                                    let _e6291 = geom_spec_var;
                                                                    let _e6292 = spec_aa_power(36f, _e6291);
                                                                    p36_aa = _e6292;
                                                                    let _e6294 = p36_aa;
                                                                    p36_e = clamp(((_e6294 + 2f) / 38f), 0.35f, 1f);
                                                                    let _e6303 = nh_g;
                                                                    let _e6305 = safe_spec_pow(_e6303, 6.5f);
                                                                    let _e6308 = nh_g;
                                                                    let _e6309 = p36_aa;
                                                                    let _e6310 = safe_spec_pow(_e6308, _e6309);
                                                                    let _e6312 = p36_e;
                                                                    let _e6316 = fres_g;
                                                                    let _e6318 = refl_mask;
                                                                    let _e6320 = ndl;
                                                                    let _e6322 = shade;
                                                                    spec_g = ((((((_e6305 * 0.42f) + (_e6310 * (0.48f * _e6312))) * _e6316) * _e6318) * _e6320) * _e6322);
                                                                    let _e6325 = colour_4;
                                                                    let _e6326 = sun_col;
                                                                    let _e6327 = spec_g;
                                                                    let _e6330 = draw;
                                                                    colour_4 = (_e6325 + ((_e6326 * f32(_e6327)) * _e6330.up.w));
                                                                }
                                                            } else {
                                                                let _e6335 = has_real_spec;
                                                                if _e6335 {
                                                                    {
                                                                        let _e6337 = t_1;
                                                                        inv_bt = (1f / max(_e6337.z, 0.02f));
                                                                        let _e6345 = t_1;
                                                                        let _e6347 = inv_bt;
                                                                        let _e6352 = t_1;
                                                                        let _e6354 = inv_bt;
                                                                        let _e6361 = t_1;
                                                                        let _e6363 = t_1;
                                                                        ochre_t = ((smoothstep(1.3f, 1.85f, (_e6345.x * _e6347)) * smoothstep(1.1f, 1.42f, (_e6352.y * _e6354))) * (1f - smoothstep(1.75f, 2.35f, (_e6361.x / max(_e6363.y, 0.02f)))));
                                                                        let _e6374 = ochre_t;
                                                                        matte_soil = mix(1f, 0.52f, _e6374);
                                                                        let _e6379 = layer_b_w;
                                                                        let _e6383 = layer_c_w;
                                                                        let _e6386 = matte_soil;
                                                                        terrain_layer_spec = ((mix(1f, 0.5f, _e6379) * mix(1f, 0.36f, _e6383)) * _e6386);
                                                                        let _e6391 = layer_b_w;
                                                                        let _e6394 = layer_c_w;
                                                                        let _e6404 = ochre_t;
                                                                        terrain_layer_gloss = (mix(14f, 8f, clamp(((_e6391 * 0.72f) + (_e6394 * 0.88f)), 0f, 1f)) * mix(1f, 0.45f, _e6404));
                                                                        let _e6408 = terrain_layer_gloss;
                                                                        let _e6409 = geom_spec_var;
                                                                        let _e6410 = spec_aa_power(_e6408, _e6409);
                                                                        terrain_gloss_aa = _e6410;
                                                                        if kEnableSsr {
                                                                            let _e6414 = spec_mask;
                                                                            let _e6417 = terrain_layer_spec;
                                                                            surf_gloss = clamp(((0.05f + (0.08f * _e6414)) * _e6417), 0f, 0.13f);
                                                                        }
                                                                        let _e6424 = omv_s2_;
                                                                        let _e6425 = omv_s2_;
                                                                        fres = (0.03f + (0.12f * (_e6424 * _e6425)));
                                                                        let _e6430 = n_hp;
                                                                        let _e6431 = h_v;
                                                                        let _e6433 = terrain_gloss_aa;
                                                                        let _e6434 = safe_spec_pow(dot(_e6430, _e6431), _e6433);
                                                                        let _e6435 = fres;
                                                                        let _e6437 = spec_mask;
                                                                        let _e6439 = terrain_layer_spec;
                                                                        let _e6441 = ndl;
                                                                        let _e6443 = shade;
                                                                        spec = ((((((_e6434 * _e6435) * _e6437) * _e6439) * _e6441) * _e6443) * 0.22f);
                                                                        let _e6448 = colour_4;
                                                                        let _e6449 = sun_col;
                                                                        let _e6450 = spec;
                                                                        let _e6453 = draw;
                                                                        colour_4 = (_e6448 + ((_e6449 * f32(_e6450)) * _e6453.up.w));
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                if kMobileFast {
                                                    if (kWorldPassMode == 2i) {
                                                        local_105 = 2i;
                                                    } else {
                                                        local_105 = 4i;
                                                    }
                                                    let _e6463 = local_105;
                                                    local_106 = _e6463;
                                                } else {
                                                    local_106 = 24i;
                                                }
                                                let _e6466 = local_106;
                                                hl_cap = _e6466;
                                                let _e6468 = headlights;
                                                let _e6474 = hl_cap;
                                                hl_count = min(i32((_e6468.count_night.x + 0.5f)), _e6474);
                                                let _e6477 = headlights;
                                                hl_night = _e6477.count_night.y;
                                                if (kWorldPassMode == 2i) {
                                                    local_107 = 42f;
                                                } else {
                                                    local_107 = 75f;
                                                }
                                                let _e6486 = local_107;
                                                hl_max_dist = _e6486;
                                                let _e6491 = hl_count;
                                                let _e6495 = hl_night;
                                                if kMobileFast {
                                                    local_108 = 0.02f;
                                                } else {
                                                    local_108 = 0.004f;
                                                }
                                                let _e6499 = local_108;
                                                let _e6503 = eye_dist;
                                                let _e6504 = hl_max_dist;
                                                let _e6506 = flags;
                                                if ((((!(kEnvProbe) && !(kWorldDayOnly)) && (_e6491 > 0i)) && (_e6495 > _e6499)) && (!(kMobileFast) || ((_e6503 < _e6504) && ((_e6506 & kFlagBillboard) == 0u)))) {
                                                    {
                                                        loop {
                                                            let _e6518 = i_6;
                                                            let _e6519 = hl_count;
                                                            if !((_e6518 < _e6519)) {
                                                                break;
                                                            }
                                                            {
                                                                let _e6525 = i_6;
                                                                let _e6528 = headlights.beams[_e6525];
                                                                origin_2 = _e6528.origin_range.xyz;
                                                                let _e6532 = i_6;
                                                                let _e6535 = headlights.beams[_e6532];
                                                                range_2 = _e6535.origin_range.w;
                                                                let _e6539 = v_position_1;
                                                                let _e6540 = origin_2;
                                                                to_p_2 = (_e6539 - _e6540);
                                                                let _e6543 = to_p_2;
                                                                let _e6544 = to_p_2;
                                                                d2_2 = dot(_e6543, _e6544);
                                                                let _e6547 = d2_2;
                                                                let _e6548 = range_2;
                                                                let _e6549 = range_2;
                                                                let _e6552 = d2_2;
                                                                if ((_e6547 >= (_e6548 * _e6549)) || (_e6552 < 0.04f)) {
                                                                    continue;
                                                                }
                                                                let _e6556 = i_6;
                                                                let _e6559 = headlights.beams[_e6556];
                                                                bdir_1 = _e6559.dir_power.xyz;
                                                                let _e6563 = to_p_2;
                                                                let _e6564 = bdir_1;
                                                                fwd_dot = dot(_e6563, _e6564);
                                                                let _e6567 = fwd_dot;
                                                                if (_e6567 <= 0.15f) {
                                                                    continue;
                                                                }
                                                                let _e6570 = i_6;
                                                                let _e6573 = headlights.beams[_e6570];
                                                                let _e6575 = v_position_1;
                                                                c_16 = (_e6573.proj * vec4<f32>(_e6575.x, _e6575.y, _e6575.z, 1f));
                                                                let _e6583 = c_16;
                                                                if (_e6583.w <= 0.05f) {
                                                                    continue;
                                                                }
                                                                let _e6587 = c_16;
                                                                let _e6589 = c_16;
                                                                buv_2 = (((_e6587.xy / vec2(_e6589.w)) * 0.5f) + vec2(0.5f));
                                                                let _e6599 = buv_2;
                                                                let _e6603 = buv_2;
                                                                let _e6608 = buv_2;
                                                                let _e6613 = buv_2;
                                                                if ((((_e6599.x <= 0f) || (_e6603.x >= 1f)) || (_e6608.y <= 0f)) || (_e6613.y >= 1f)) {
                                                                    continue;
                                                                }
                                                                let _e6618 = buv_2;
                                                                let _e6619 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e6618);
                                                                ck_2 = _e6619;
                                                                let _e6621 = ck_2;
                                                                let _e6623 = ck_2;
                                                                let _e6626 = ck_2;
                                                                let _e6629 = ck_2;
                                                                pattern_1 = (max(max(_e6621.x, _e6623.y), _e6626.z) * max(_e6629.w, 0.25f));
                                                                let _e6635 = d2_2;
                                                                dist_2 = sqrt(_e6635);
                                                                let _e6639 = dist_2;
                                                                let _e6640 = range_2;
                                                                att_u_1 = clamp(f32((1f - (_e6639 / _e6640))), 0f, 1f);
                                                                if kMobileFast {
                                                                    let _e6648 = att_u_1;
                                                                    let _e6649 = att_u_1;
                                                                    local_109 = (_e6648 * sqrt(_e6649));
                                                                } else {
                                                                    let _e6652 = att_u_1;
                                                                    local_109 = pow(_e6652, 1.42f);
                                                                }
                                                                let _e6656 = local_109;
                                                                att_2 = _e6656;
                                                                let _e6660 = buv_2;
                                                                let _e6666 = buv_2;
                                                                let _e6673 = buv_2;
                                                                let _e6680 = buv_2;
                                                                edge_2 = (((smoothstep(0f, 0.16f, _e6660.x) * (1f - smoothstep(0.84f, 1f, _e6666.x))) * smoothstep(0f, 0.14f, _e6673.y)) * (1f - smoothstep(0.86f, 1f, _e6680.y)));
                                                                let _e6686 = n_16;
                                                                let _e6687 = to_p_2;
                                                                let _e6689 = dist_2;
                                                                nl_hl_2 = dot(_e6686, vec3<f32>((-(_e6687) / vec3(_e6689))));
                                                                let _e6698 = nl_hl_2;
                                                                let _e6702 = nl_hl_2;
                                                                facing_2 = (smoothstep(-0.05f, 0.04f, _e6698) * mix(0.32f, 1f, clamp(_e6702, 0f, 1f)));
                                                                let _e6709 = hl_sum;
                                                                let _e6710 = i_6;
                                                                let _e6713 = headlights.beams[_e6710];
                                                                let _e6721 = pattern_1;
                                                                let _e6723 = att_2;
                                                                let _e6725 = edge_2;
                                                                let _e6727 = facing_2;
                                                                let _e6729 = i_6;
                                                                let _e6732 = headlights.beams[_e6729];
                                                                hl_sum = (_e6709 + ((((((_e6713.color.xyz * vec3<f32>(1f, 0.98f, 0.94f)) * _e6721) * _e6723) * _e6725) * _e6727) * _e6732.dir_power.w));
                                                            }
                                                            continuing {
                                                                let _e6522 = i_6;
                                                                i_6 = (_e6522 + 1i);
                                                            }
                                                        }
                                                        let _e6737 = hl_sum;
                                                        let _e6740 = hl_sum;
                                                        hl_sum = (_e6737 / (vec3(1f) + (_e6740 * 0.14f)));
                                                        let _e6745 = is_road_pix;
                                                        if _e6745 {
                                                            let _e6746 = hl_sum;
                                                            let _e6748 = road_layer_spec;
                                                            let _e6750 = road_spec_mod;
                                                            let _e6752 = spec_mask;
                                                            local_110 = (_e6746 * (((0.12f * _e6748) * _e6750) * max(_e6752, 0.35f)));
                                                        } else {
                                                            local_110 = vec3(0f);
                                                        }
                                                        let _e6760 = local_110;
                                                        hl_road_spec = _e6760;
                                                        let _e6762 = colour_4;
                                                        let _e6763 = albedo_shaded;
                                                        let _e6764 = hl_sum;
                                                        let _e6766 = hl_road_spec;
                                                        let _e6768 = hl_night;
                                                        let _e6770 = draw;
                                                        colour_4 = (_e6762 + ((((_e6763 * _e6764) + _e6766) * _e6768) * _e6770.up.w));
                                                    }
                                                }
                                                if kMobileFast {
                                                    local_111 = 2i;
                                                } else {
                                                    local_111 = 6i;
                                                }
                                                let _e6778 = local_111;
                                                dyn_cap = _e6778;
                                                let _e6780 = frame;
                                                let _e6787 = dyn_cap;
                                                dyn_count = clamp(i32((_e6780.dyn_light_meta.x + 0.5f)), 0i, _e6787);
                                                let _e6793 = dyn_count;
                                                let _e6797 = flags;
                                                if (((!(kEnvProbe) && !(kWorldDayOnly)) && (_e6793 > 0i)) && ((_e6797 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e6808 = is_road_pix;
                                                        if _e6808 {
                                                            local_112 = 24f;
                                                        } else {
                                                            local_112 = 14f;
                                                        }
                                                        let _e6812 = local_112;
                                                        w_spec_pow = _e6812;
                                                        let _e6814 = is_road_pix;
                                                        if _e6814 {
                                                            let _e6816 = road_layer_spec;
                                                            let _e6818 = road_spec_mod;
                                                            let _e6820 = spec_mask;
                                                            local_115 = (((0.28f * _e6816) * _e6818) * _e6820);
                                                        } else {
                                                            let _e6822 = refl_strength;
                                                            if (_e6822 > 0.01f) {
                                                                let _e6826 = refl_mask;
                                                                local_114 = (0.35f * _e6826);
                                                            } else {
                                                                let _e6828 = has_real_spec;
                                                                if _e6828 {
                                                                    let _e6830 = spec_mask;
                                                                    local_113 = (0.12f * _e6830);
                                                                } else {
                                                                    local_113 = 0f;
                                                                }
                                                                let _e6834 = local_113;
                                                                local_114 = _e6834;
                                                            }
                                                            let _e6836 = local_114;
                                                            local_115 = _e6836;
                                                        }
                                                        let _e6838 = local_115;
                                                        w_spec_gain = _e6838;
                                                        let _e6840 = frame;
                                                        if (_e6840.ground_color.w >= -0.5f) {
                                                            local_116 = 1f;
                                                        } else {
                                                            local_116 = 0f;
                                                        }
                                                        let _e6849 = local_116;
                                                        let _e6852 = up_10;
                                                        let _e6853 = sun_8;
                                                        let _e6858 = frame;
                                                        day_sun_w = ((_e6849 * smoothstep(0.06f, 0.3f, dot(_e6852, _e6853))) * (1f - clamp(_e6858.sky_color.w, 0f, 1f)));
                                                        loop {
                                                            let _e6869 = i_7;
                                                            let _e6870 = dyn_count;
                                                            if !((_e6869 < _e6870)) {
                                                                break;
                                                            }
                                                            {
                                                                let _e6876 = i_7;
                                                                let _e6879 = frame.dyn_light_pos[_e6876];
                                                                lpos = _e6879.xyz;
                                                                let _e6882 = i_7;
                                                                let _e6885 = frame.dyn_light_pos[_e6882];
                                                                radius = max(_e6885.w, 0.5f);
                                                                let _e6890 = lpos;
                                                                let _e6891 = v_position_1;
                                                                to_l = (_e6890 - _e6891);
                                                                let _e6894 = to_l;
                                                                let _e6895 = to_l;
                                                                d2_3 = dot(_e6894, _e6895);
                                                                let _e6898 = radius;
                                                                let _e6899 = radius;
                                                                r2_1 = (_e6898 * _e6899);
                                                                let _e6902 = d2_3;
                                                                let _e6903 = r2_1;
                                                                let _e6905 = d2_3;
                                                                if ((_e6902 >= _e6903) || (_e6905 < 0.0001f)) {
                                                                    continue;
                                                                }
                                                                let _e6909 = d2_3;
                                                                dist_3 = sqrt(_e6909);
                                                                let _e6912 = to_l;
                                                                let _e6913 = dist_3;
                                                                L = vec3<f32>((_e6912 / vec3(_e6913)));
                                                                let _e6918 = n_16;
                                                                let _e6919 = L;
                                                                ndl_l = max(dot(_e6918, _e6919), 0f);
                                                                let _e6924 = ndl_l;
                                                                if (_e6924 <= 0.001f) {
                                                                    continue;
                                                                }
                                                                let _e6927 = d2_3;
                                                                let _e6928 = r2_1;
                                                                ratio = f32((_e6927 / _e6928));
                                                                let _e6933 = ratio;
                                                                let _e6934 = ratio;
                                                                win = clamp((1f - (_e6933 * _e6934)), 0f, 1f);
                                                                let _e6941 = win;
                                                                let _e6942 = win;
                                                                let _e6946 = d2_3;
                                                                att_3 = ((_e6941 * _e6942) / f32((1f + (0.28f * _e6946))));
                                                                let _e6952 = i_7;
                                                                let _e6955 = frame.dyn_light_col[_e6952];
                                                                raw_lc = _e6955.xyz;
                                                                let _e6958 = raw_lc;
                                                                let _e6960 = raw_lc;
                                                                let _e6965 = raw_lc;
                                                                let _e6967 = raw_lc;
                                                                is_red_brake = ((_e6958.x > (_e6960.y * 4.5f)) && (_e6965.x > (_e6967.z * 6f)));
                                                                let _e6974 = is_red_brake;
                                                                if _e6974 {
                                                                    let _e6977 = day_sun_w;
                                                                    local_117 = mix(1f, 0.05f, _e6977);
                                                                } else {
                                                                    let _e6981 = day_sun_w;
                                                                    local_117 = mix(1f, 0.65f, _e6981);
                                                                }
                                                                let _e6984 = local_117;
                                                                dyn_day_atten = _e6984;
                                                                let _e6986 = raw_lc;
                                                                let _e6987 = att_3;
                                                                let _e6988 = dyn_day_atten;
                                                                lcol = (_e6986 * (_e6987 * _e6988));
                                                                let _e6992 = dyn_diff;
                                                                let _e6993 = lcol;
                                                                let _e6994 = ndl_l;
                                                                dyn_diff = (_e6992 + (_e6993 * _e6994));
                                                                let _e6998 = w_spec_gain;
                                                                if (!(kMobileFast) && (_e6998 > 0.005f)) {
                                                                    {
                                                                        let _e7002 = L;
                                                                        let _e7003 = view;
                                                                        let _e7004 = safe_half_vec(_e7002, _e7003);
                                                                        H_l = _e7004;
                                                                        let _e7006 = n_16;
                                                                        let _e7007 = H_l;
                                                                        nh_l = clamp(dot(_e7006, _e7007), 0f, 1f);
                                                                        let _e7013 = i_7;
                                                                        let _e7016 = frame.dyn_light_col[_e7013];
                                                                        spec_s = max(_e7016.w, 0f);
                                                                        let _e7021 = dyn_spec;
                                                                        let _e7022 = lcol;
                                                                        let _e7023 = nh_l;
                                                                        let _e7024 = w_spec_pow;
                                                                        let _e7025 = safe_spec_pow(_e7023, _e7024);
                                                                        let _e7028 = w_spec_gain;
                                                                        let _e7029 = ndl_l;
                                                                        let _e7031 = spec_s;
                                                                        dyn_spec = (_e7021 + ((_e7022 * f32(_e7025)) * ((_e7028 * _e7029) * _e7031)));
                                                                    }
                                                                }
                                                            }
                                                            continuing {
                                                                let _e6873 = i_7;
                                                                i_7 = (_e6873 + 1i);
                                                            }
                                                        }
                                                        let _e7035 = colour_4;
                                                        let _e7036 = albedo_shaded;
                                                        let _e7037 = dyn_diff;
                                                        let _e7039 = dyn_spec;
                                                        let _e7041 = ao;
                                                        let _e7043 = draw;
                                                        colour_4 = (_e7035 + ((((_e7036 * _e7037) + _e7039) * _e7041) * _e7043.up.w));
                                                    }
                                                }
                                                let _e7048 = has_em;
                                                if _e7048 {
                                                    {
                                                        let _e7049 = v_emissive_thresh_1;
                                                        let _e7052 = v_emissive_thresh_1;
                                                        let _e7055 = frame;
                                                        lit_flag = smoothstep((_e7049 - 0.04f), (_e7052 + 0.04f), _e7055.sky_color.w);
                                                        let _e7060 = lit_flag;
                                                        let _e7061 = emissive_force;
                                                        em_gain = max(_e7060, _e7061);
                                                        let _e7064 = em_gain;
                                                        if (_e7064 > 0.002f) {
                                                            {
                                                                let _e7067 = v_uv0_1;
                                                                let _e7068 = draw;
                                                                em_uv_1 = (_e7067 * _e7068.tint.xy);
                                                                let _e7073 = has_lm;
                                                                if _e7073 {
                                                                    let _e7074 = em_uv_1;
                                                                    let _e7075 = textureSample(layer_c_tex, layer_c_smp, _e7074);
                                                                    local_118 = _e7075.xyz;
                                                                } else {
                                                                    let _e7077 = em_uv_1;
                                                                    let _e7078 = textureSample(light_map_tex, light_map_smp, _e7077);
                                                                    local_118 = _e7078.xyz;
                                                                }
                                                                let _e7081 = local_118;
                                                                em_1 = _e7081;
                                                                let _e7083 = colour_4;
                                                                let _e7084 = em_1;
                                                                let _e7085 = em_gain;
                                                                let _e7088 = frame;
                                                                let _e7093 = draw;
                                                                colour_4 = (_e7083 + (((_e7084 * _e7085) * (1.6f * _e7088.mat_water_shallow.w)) * _e7093.up.w));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e7102 = frame;
                                                let _e7109 = has_lm;
                                                let _e7110 = has_em;
                                                if (((!(kWorldDayOnly) && (kWorldPassMode != 2i)) && (_e7102.ground_color.w < -0.5f)) && (_e7109 || _e7110)) {
                                                    {
                                                        let _e7113 = draw;
                                                        ip = unpack2x16float(bitcast<u32>(_e7113.params.w));
                                                        let _e7119 = frame;
                                                        amb = _e7119.ambient_color.xyz;
                                                        let _e7123 = has_lm;
                                                        if _e7123 {
                                                            {
                                                                let _e7124 = flags;
                                                                if ((_e7124 & kFlagAoMap) != 0u) {
                                                                    let _e7128 = v_uv2_1;
                                                                    let _e7129 = textureSample(ao_map_tex, ao_map_smp, _e7128);
                                                                    local_119 = _e7129.y;
                                                                } else {
                                                                    local_119 = 1f;
                                                                }
                                                                let _e7133 = local_119;
                                                                ao_i = _e7133;
                                                                let _e7135 = t_1;
                                                                let _e7137 = ip;
                                                                let _e7140 = v_uv2_1;
                                                                let _e7141 = sample_light_map_clamp(_e7140);
                                                                let _e7143 = ao_i;
                                                                let _e7146 = amb;
                                                                colour_4 = ((_e7135.xyz * _e7137.x) * (_e7141.xyz + ((_e7143 + 0.05f) * _e7146)));
                                                                let _e7150 = has_em;
                                                                if _e7150 {
                                                                    let _e7151 = colour_4;
                                                                    let _e7152 = v_uv0_1;
                                                                    let _e7153 = draw;
                                                                    let _e7157 = textureSample(layer_c_tex, layer_c_smp, (_e7152 * _e7153.tint.xy));
                                                                    let _e7159 = ip;
                                                                    colour_4 = (_e7151 + (_e7157.xyz * _e7159.x));
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e7163 = t_1;
                                                                let _e7165 = ip;
                                                                let _e7168 = amb;
                                                                let _e7170 = v_uv0_1;
                                                                let _e7171 = draw;
                                                                let _e7175 = textureSample(light_map_tex, light_map_smp, (_e7170 * _e7171.tint.xy));
                                                                let _e7177 = ip;
                                                                colour_4 = (((_e7163.xyz * _e7165.x) * _e7168) + (_e7175.xyz * _e7177.x));
                                                            }
                                                        }
                                                        let _e7181 = colour_4;
                                                        let _e7182 = draw;
                                                        colour_4 = (_e7181 * _e7182.up.w);
                                                    }
                                                }
                                                let _e7186 = frame;
                                                let _e7191 = blend_2;
                                                let _e7194 = flags;
                                                let _e7200 = draw;
                                                if ((((_e7186.track_crowd_light.w > 0.5f) && (_e7191 == kOpaque)) && (_e7194 == 2049u)) && (abs((_e7200.params.w - 1f)) < 0.001f)) {
                                                    {
                                                        let _e7211 = n_16;
                                                        let _e7212 = up_10;
                                                        crowd_u = clamp((0.5f + (0.5f * dot(_e7211, _e7212))), 0f, 1f);
                                                        let _e7220 = frame;
                                                        c_dark = clamp(_e7220.track_crowd_dark.xyz, vec3(0.2f), vec3(1.5f));
                                                        let _e7229 = frame;
                                                        c_light = clamp(_e7229.track_crowd_light.xyz, vec3(0.5f), vec3(2f));
                                                        let _e7246 = crowd_u;
                                                        c_def = mix(vec3<f32>(0.501f, 0.521f, 0.541f), vec3<f32>(1.5f, 1.5f, 1.5f), vec3(_e7246));
                                                        let _e7250 = colour_4;
                                                        let _e7251 = c_dark;
                                                        let _e7252 = c_light;
                                                        let _e7253 = crowd_u;
                                                        let _e7256 = c_def;
                                                        colour_4 = (_e7250 * clamp((mix(_e7251, _e7252, vec3(_e7253)) / max(_e7256, vec3(0.1f))), vec3(0.55f), vec3(1.55f)));
                                                    }
                                                }
                                                let _e7267 = colour_4;
                                                let _e7268 = eye_dist;
                                                let _e7269 = view;
                                                let _e7271 = up_10;
                                                let _e7272 = sun_8;
                                                let _e7273 = apply_haze_dir(_e7267, _e7268, -(_e7269), _e7271, _e7272);
                                                colour_4 = _e7273;
                                                let _e7280 = blend_2;
                                                if ((kWorldPassMode == 2i) || ((kWorldPassMode == 3i) && (_e7280 == kCoverage))) {
                                                    {
                                                        let _e7284 = a2c_alpha;
                                                        alpha = _e7284;
                                                    }
                                                } else {
                                                    let _e7290 = blend_2;
                                                    if (((kWorldPassMode == 3i) || (kWorldPassMode == 5i)) && (_e7290 == kAlpha)) {
                                                        {
                                                            let _e7293 = flags;
                                                            let _e7297 = flags;
                                                            if (((_e7293 & kFlagVertexFade) != 0u) && ((_e7297 & kFlagDecalNoise) != 0u)) {
                                                                {
                                                                    let _e7302 = draw;
                                                                    c4_ = unpack2x16float(bitcast<u32>(_e7302.params.w));
                                                                    let _e7308 = v_uv0_1;
                                                                    let _e7309 = draw;
                                                                    let _e7313 = textureSample(splat_map_tex, splat_map_smp, (_e7308 * _e7309.tint.zw));
                                                                    mask_s = _e7313;
                                                                    let _e7315 = c4_;
                                                                    if (_e7315.y < 0f) {
                                                                        {
                                                                            let _e7319 = mask_s;
                                                                            if (_e7319.w < 0.99f) {
                                                                                let _e7323 = mask_s;
                                                                                local_120 = _e7323.w;
                                                                            } else {
                                                                                let _e7325 = mask_s;
                                                                                local_120 = dot(_e7325.xyz, vec3(0.3333f));
                                                                            }
                                                                            let _e7331 = local_120;
                                                                            mask_val = _e7331;
                                                                            let _e7333 = t_1;
                                                                            let _e7335 = mask_val;
                                                                            let _e7339 = v_colour_1;
                                                                            alpha = ((_e7333.w * _e7335) * smoothstep(0.02f, 0.98f, clamp(_e7339.w, 0f, 1f)));
                                                                        }
                                                                    } else {
                                                                        {
                                                                            let _e7346 = mask_s;
                                                                            if (_e7346.w < 0.99f) {
                                                                                let _e7350 = mask_s;
                                                                                local_121 = _e7350.w;
                                                                            } else {
                                                                                let _e7352 = mask_s;
                                                                                local_121 = dot(_e7352.xyz, vec3(0.3333f));
                                                                            }
                                                                            let _e7358 = local_121;
                                                                            noise_v = _e7358;
                                                                            let _e7360 = c4_;
                                                                            gain = min(abs(_e7360.x), 3.5f);
                                                                            let _e7366 = c4_;
                                                                            namp = min(abs(_e7366.y), 2.5f);
                                                                            let _e7373 = gain;
                                                                            let _e7374 = v_colour_1;
                                                                            let _e7380 = namp;
                                                                            let _e7381 = noise_v;
                                                                            fade = clamp(((0.5f + (_e7373 * (_e7374.w - 0.5f))) - (_e7380 * (_e7381 - 0.5f))), 0f, 1f);
                                                                            let _e7390 = t_1;
                                                                            let _e7392 = fade;
                                                                            alpha = (_e7390.w * _e7392);
                                                                        }
                                                                    }
                                                                }
                                                            } else {
                                                                let _e7394 = flags;
                                                                if ((_e7394 & kFlagRoad) != 0u) {
                                                                    {
                                                                        let _e7399 = v_colour_1;
                                                                        let _e7408 = eye_dist;
                                                                        alpha = ((1f - clamp(_e7399.z, 0f, 1f)) * (1f - smoothstep(100f, 200f, f32(_e7408))));
                                                                    }
                                                                } else {
                                                                    let _e7413 = flags;
                                                                    if ((_e7413 & kFlagVertexLit) != 0u) {
                                                                        {
                                                                            let _e7417 = t_1;
                                                                            alpha = clamp(_e7417.w, 0f, 1f);
                                                                        }
                                                                    } else {
                                                                        {
                                                                            let _e7422 = t_1;
                                                                            let _e7424 = flags;
                                                                            if ((_e7424 & kFlagVertexFade) != 0u) {
                                                                                let _e7428 = v_colour_1;
                                                                                local_122 = _e7428.x;
                                                                            } else {
                                                                                let _e7430 = v_colour_1;
                                                                                local_122 = _e7430.w;
                                                                            }
                                                                            let _e7433 = local_122;
                                                                            alpha = (_e7422.w * _e7433);
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e7435 = colour_4;
                                                let _e7436 = out_rgb(_e7435);
                                                encoded_2 = _e7436;
                                                let _e7438 = blend_2;
                                                if (_e7438 == kAlpha) {
                                                    {
                                                        let _e7440 = encoded_2;
                                                        let _e7441 = alpha;
                                                        let _e7442 = (_e7440 * _e7441);
                                                        let _e7443 = alpha;
                                                        out_color = vec4<f32>(_e7442.x, _e7442.y, _e7442.z, _e7443);
                                                        return;
                                                    }
                                                } else {
                                                    let _e7448 = blend_2;
                                                    if ((_e7448 == kOpaque) && kLinearOut) {
                                                        {
                                                            let _e7451 = encoded_2;
                                                            let _e7452 = surf_gloss;
                                                            out_color = vec4<f32>(_e7451.x, _e7451.y, _e7451.z, _e7452);
                                                            return;
                                                        }
                                                    } else {
                                                        {
                                                            let _e7457 = encoded_2;
                                                            let _e7458 = alpha;
                                                            out_color = vec4<f32>(_e7457.x, _e7457.y, _e7457.z, _e7458);
                                                            return;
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

@fragment 
fn main(@location(0) v_position: vec3<f32>, @location(1) v_normal: vec3<f32>, @location(2) v_uv0_: vec2<f32>, @location(3) v_uv1_: vec2<f32>, @location(4) v_colour: vec4<f32>, @location(5) @interpolate(flat) v_fade: vec2<f32>, @location(7) v_uv2_: vec2<f32>, @location(8) @interpolate(flat) v_emissive_thresh: f32, @builtin(position) gl_FragCoord: vec4<f32>) -> FragmentOutput {
    v_position_1 = v_position;
    v_normal_1 = v_normal;
    v_uv0_1 = v_uv0_;
    v_uv1_1 = v_uv1_;
    v_colour_1 = v_colour;
    v_fade_1 = v_fade;
    v_uv2_1 = v_uv2_;
    v_emissive_thresh_1 = v_emissive_thresh;
    gl_FragCoord_1 = gl_FragCoord;
    main_1();
    let _e318 = out_color;
    return FragmentOutput(_e318);
}
