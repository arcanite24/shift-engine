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

fn perturb_normal_dxy_dp_duv(n_6: vec3<f32>, dp1_: vec3<f32>, dp2_: vec3<f32>, duv1_: vec2<f32>, duv2_: vec2<f32>, dxy: vec2<f32>) -> vec3<f32> {
    var n_7: vec3<f32>;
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

    n_7 = n_6;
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
    let _e243 = n_7;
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
        let _e288 = n_7;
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
        let _e327 = n_7;
        local_18 = _e327;
    }
    let _e329 = local_18;
    return _e329;
}

fn perturb_normal_dxy_dp(n_8: vec3<f32>, dp1_2: vec3<f32>, dp2_2: vec3<f32>, uv_6: vec2<f32>, dxy_2: vec2<f32>) -> vec3<f32> {
    var n_9: vec3<f32>;
    var dp1_3: vec3<f32>;
    var dp2_3: vec3<f32>;
    var uv_7: vec2<f32>;
    var dxy_3: vec2<f32>;

    n_9 = n_8;
    dp1_3 = dp1_2;
    dp2_3 = dp2_2;
    uv_7 = uv_6;
    dxy_3 = dxy_2;
    let _e229 = n_9;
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

fn perturb_normal_dxy(n_10: vec3<f32>, pos: vec3<f32>, uv_8: vec2<f32>, dxy_4: vec2<f32>) -> vec3<f32> {
    var n_11: vec3<f32>;
    var pos_1: vec3<f32>;
    var uv_9: vec2<f32>;
    var dxy_5: vec2<f32>;

    n_11 = n_10;
    pos_1 = pos;
    uv_9 = uv_8;
    dxy_5 = dxy_4;
    let _e227 = n_11;
    let _e228 = pos_1;
    let _e229 = dpdx(_e228);
    let _e230 = pos_1;
    let _e231 = dpdy(_e230);
    let _e232 = uv_9;
    let _e233 = dxy_5;
    let _e234 = perturb_normal_dxy_dp(_e227, _e229, _e231, _e232, _e233);
    return _e234;
}

fn perturb_normal(n_12: vec3<f32>, pos_2: vec3<f32>, uv_10: vec2<f32>, nm_xy: vec2<f32>) -> vec3<f32> {
    var n_13: vec3<f32>;
    var pos_3: vec3<f32>;
    var uv_11: vec2<f32>;
    var nm_xy_1: vec2<f32>;

    n_13 = n_12;
    pos_3 = pos_2;
    uv_11 = uv_10;
    nm_xy_1 = nm_xy;
    let _e227 = n_13;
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

fn hex_hash22_(p_14: vec2<f32>) -> vec2<f32> {
    var p_15: vec2<f32>;
    var p3_: vec3<f32>;

    p_15 = p_14;
    let _e221 = p_15;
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
    var blend_1: u32;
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
    var up_10: vec3<f32>;
    var sun_8: vec3<f32>;
    var to_eye: vec3<f32>;
    var eye_dist: f32;
    var view: vec3<f32>;
    var n_geom: vec3<f32>;
    var fn_: vec3<f32>;
    var local_26: vec3<f32>;
    var local_27: vec3<f32>;
    var sun_col: vec3<f32>;
    var local_28: vec3<f32>;
    var sky_col: vec3<f32>;
    var local_29: vec3<f32>;
    var gnd_col: vec3<f32>;
    var local_30: f32;
    var shadow_scale: f32;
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
    var c_11: vec4<f32>;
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
    var c_12: vec4<f32>;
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
    var local_31: f32;
    var rn_spec: f32;
    var r_mod: vec3<f32>;
    var vc: vec3<f32>;
    var local_32: vec3<f32>;
    var vc_1: vec3<f32>;
    var local_33: vec3<f32>;
    var n_14: vec3<f32>;
    var spec_slot_is_norm_b: bool = false;
    var explicit_norm_b: bool;
    var sp_avg: vec4<f32>;
    var local_34: f32;
    var local_35: f32;
    var local_36: f32;
    var nm_near: f32;
    var local_37: f32;
    var local_38: f32;
    var local_39: f32;
    var nm_far: f32;
    var fade_nm: f32;
    var hex_global_nm: bool;
    var nm_uv: vec2<f32>;
    var local_40: vec3<f32>;
    var nm_dp1_: vec3<f32>;
    var local_41: vec3<f32>;
    var nm_dp2_: vec3<f32>;
    var local_42: vec2<f32>;
    var nm_dx: vec2<f32>;
    var local_43: vec2<f32>;
    var nm_dy: vec2<f32>;
    var nm_dxy: vec2<f32>;
    var _n1_: vec2<f32>;
    var _n2_: vec2<f32>;
    var _n3_: vec2<f32>;
    var local_44: vec2<f32>;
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
    var local_45: vec3<f32>;
    var n_h0_: vec3<f32>;
    var n_h1_: vec3<f32>;
    var n_m: vec3<f32>;
    var n_l2_: f32;
    var local_46: vec3<f32>;
    var spec_mask: f32 = 1f;
    var has_real_spec: bool;
    var sp_uv: vec2<f32>;
    var sp_dx: vec2<f32>;
    var sp_dy: vec2<f32>;
    var sp_sample: vec4<f32>;
    var _s1_: vec4<f32>;
    var _s2_: vec4<f32>;
    var _s3_: vec4<f32>;
    var local_47: vec4<f32>;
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
    var local_48: f32;
    var sh_dist_lim: f32;
    var local_49: vec3<f32>;
    var sh_pos: vec3<f32>;
    var local_50: vec3<f32>;
    var s_val: f32;
    var local_51: f32;
    var local_52: f32;
    var shade: f32;
    var local_53: f32;
    var ibl_amb: f32;
    var is_prop_pix: bool;
    var is_veg_pix: bool;
    var local_54: f32;
    var day_bounce: f32;
    var local_55: f32;
    var local_56: f32;
    var amb_day_gain: f32;
    var local_57: vec3<f32>;
    var hemi_amb: vec3<f32>;
    var emissive_force: f32;
    var has_lm: bool;
    var has_em: bool;
    var lm_irrad: vec3<f32> = vec3(0f);
    var lm_gain: f32;
    var is_terrain_or_road: bool;
    var local_58: f32;
    var vcol_a_dark: f32;
    var albedo_shaded: vec3<f32>;
    var local_59: vec3<f32>;
    var sh_amb_mod: vec3<f32>;
    var local_60: f32;
    var ndl_eff: f32;
    var light: vec3<f32>;
    var colour_4: vec3<f32>;
    var surf_gloss: f32 = 0f;
    var road_layer_spec: f32 = 0f;
    var road_layer_gloss: f32 = 1f;
    var is_road_pix: bool;
    var inv_b: f32;
    var rb_ratio: f32;
    var gb_ratio: f32;
    var rg_ratio: f32;
    var ochre_mask: f32;
    var local_61: f32;
    var dirt_road: f32;
    var road_asphalt_w: f32;
    var road_day: f32;
    var nv_road: f32;
    var road_refl_dir: vec3<f32>;
    var rs_dot: f32;
    var rs2_: f32;
    var local_62: f32;
    var road_sun_align: f32;
    var road_env_col: vec3<f32>;
    var omv_rd: f32;
    var omv_rd2_: f32;
    var road_env_fres: f32;
    var refl_mask: f32 = 1f;
    var nv_r: f32;
    var r_dir: vec3<f32>;
    var r_up: f32;
    var refl_mip: f32;
    var local_63: vec3<f32>;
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
    var local_64: f32;
    var road_spec_scale: f32;
    var local_65: f32;
    var road_gloss: f32;
    var rp: vec2<f32>;
    var local_66: f32;
    var aa_gloss_cap: f32;
    var eff_gloss_raw: f32;
    var eff_gloss: f32;
    var road_aa_e: f32;
    var local_67: f32;
    var fres_r: f32;
    var nh_r: f32;
    var nh_r2_: f32;
    var road_sun_vis: f32;
    var local_68: f32;
    var broad_spec: f32;
    var spec_r: f32;
    var local_69: f32;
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
    var local_70: i32;
    var local_71: i32;
    var hl_cap: i32;
    var hl_count: i32;
    var hl_night: f32;
    var local_72: f32;
    var hl_max_dist: f32;
    var local_73: f32;
    var hl_sum: vec3<f32> = vec3(0f);
    var i_4: i32 = 0i;
    var origin: vec3<f32>;
    var range: f32;
    var to_p: vec3<f32>;
    var d2_: f32;
    var bdir: vec3<f32>;
    var fwd_dot: f32;
    var c_13: vec4<f32>;
    var buv: vec2<f32>;
    var ck: vec4<f32>;
    var pattern: f32;
    var dist: f32;
    var att_u: f32;
    var local_74: f32;
    var att: f32;
    var edge: f32;
    var nl_hl: f32;
    var facing: f32;
    var local_75: vec3<f32>;
    var hl_road_spec: vec3<f32>;
    var local_76: i32;
    var dyn_cap: i32;
    var dyn_count: i32;
    var dyn_diff: vec3<f32> = vec3(0f);
    var dyn_spec: vec3<f32> = vec3(0f);
    var local_77: f32;
    var w_spec_pow: f32;
    var local_78: f32;
    var local_79: f32;
    var local_80: f32;
    var w_spec_gain: f32;
    var local_81: f32;
    var day_sun_w: f32;
    var i_5: i32 = 0i;
    var lpos: vec3<f32>;
    var radius: f32;
    var to_l: vec3<f32>;
    var d2_1: f32;
    var r2_1: f32;
    var dist_1: f32;
    var L: vec3<f32>;
    var ndl_l: f32;
    var ratio: f32;
    var win: f32;
    var att_1: f32;
    var raw_lc: vec3<f32>;
    var is_red_brake: bool;
    var local_82: f32;
    var dyn_day_atten: f32;
    var lcol: vec3<f32>;
    var H_l: vec3<f32>;
    var nh_l: f32;
    var spec_s: f32;
    var lit_flag: f32;
    var em_gain: f32;
    var em_uv: vec2<f32>;
    var local_83: vec3<f32>;
    var em: vec3<f32>;
    var ip: vec2<f32>;
    var amb: vec3<f32>;
    var local_84: f32;
    var ao_i: f32;
    var crowd_u: f32;
    var c_dark: vec3<f32>;
    var c_light: vec3<f32>;
    var c_def: vec3<f32>;
    var alpha: f32 = 1f;
    var encoded: vec3<f32>;

    let _e219 = draw;
    blend_1 = (u32((_e219.params.x + 0.5f)) & 3u);
    let _e228 = draw;
    flags = u32(round(_e228.params.y));
    need_quad_uv_deriv = (!(kMobileFast) && (kWorldPassMode != 4i));
    need_quad_pos_deriv = (!(kMobileFast) && (kWorldPassMode != 4i));
    let _e244 = need_quad_pos_deriv;
    if _e244 {
        let _e245 = v_position_1;
        let _e246 = dpdx(_e245);
        local_19 = _e246;
    } else {
        local_19 = vec3(0f);
    }
    let _e250 = local_19;
    dp1_quad = _e250;
    let _e252 = need_quad_pos_deriv;
    if _e252 {
        let _e253 = v_position_1;
        let _e254 = dpdy(_e253);
        local_20 = _e254;
    } else {
        local_20 = vec3(0f);
    }
    let _e258 = local_20;
    dp2_quad = _e258;
    let _e260 = need_quad_uv_deriv;
    if _e260 {
        let _e261 = v_uv0_1;
        let _e262 = dpdx(_e261);
        local_21 = _e262;
    } else {
        local_21 = vec2(0f);
    }
    let _e266 = local_21;
    uv0_dx_quad = _e266;
    let _e268 = need_quad_uv_deriv;
    if _e268 {
        let _e269 = v_uv0_1;
        let _e270 = dpdy(_e269);
        local_22 = _e270;
    } else {
        local_22 = vec2(0f);
    }
    let _e274 = local_22;
    uv0_dy_quad = _e274;
    let _e283 = flags;
    need_geom_spec_aa = (((!(kEnvProbe) && (kWorldPassMode != 2i)) && (kWorldPassMode != 4i)) && ((_e283 & 34u) == 0u));
    let _e292 = need_geom_spec_aa;
    let _e293 = v_normal_1;
    let _e294 = v_normal_1;
    if (_e292 && (dot(_e293, _e294) > 0.00000001f)) {
        let _e299 = v_normal_1;
        local_23 = normalize(_e299);
    } else {
        local_23 = vec3<f32>(0f, 1f, 0f);
    }
    let _e306 = local_23;
    v_norm_dir = _e306;
    let _e308 = need_geom_spec_aa;
    if _e308 {
        let _e309 = v_norm_dir;
        let _e310 = dpdx(_e309);
        local_24 = _e310;
    } else {
        local_24 = vec3(0f);
    }
    let _e314 = local_24;
    dndx_q = _e314;
    let _e316 = need_geom_spec_aa;
    if _e316 {
        let _e317 = v_norm_dir;
        let _e318 = dpdy(_e317);
        local_25 = _e318;
    } else {
        local_25 = vec3(0f);
    }
    let _e322 = local_25;
    dndy_q = _e322;
    let _e326 = dndx_q;
    let _e327 = dndx_q;
    let _e329 = dndy_q;
    let _e330 = dndy_q;
    geom_spec_var = min(0.18f, (0.25f * (dot(_e326, _e327) + dot(_e329, _e330))));
    let _e336 = draw;
    up_10 = normalize(_e336.up.xyz);
    let _e341 = draw;
    sun_8 = normalize(_e341.sun.xyz);
    let _e346 = frame;
    let _e349 = v_position_1;
    to_eye = (_e346.eye.xyz - _e349);
    let _e352 = to_eye;
    eye_dist = length(_e352);
    let _e355 = to_eye;
    let _e356 = eye_dist;
    view = vec3<f32>((_e355 / vec3(max(_e356, 0.0001f))));
    let _e364 = v_normal_1;
    let _e365 = v_normal_1;
    if (dot(_e364, _e365) > 0.00000001f) {
        {
            let _e369 = v_normal_1;
            n_geom = normalize(_e369);
        }
    } else {
        {
            let _e371 = dp1_quad;
            let _e372 = dp2_quad;
            fn_ = cross(_e371, _e372);
            let _e375 = fn_;
            let _e376 = fn_;
            if (dot(_e375, _e376) > 0.0000000001f) {
                let _e380 = fn_;
                local_26 = vec3<f32>(normalize(_e380));
            } else {
                let _e383 = up_10;
                local_26 = _e383;
            }
            let _e385 = local_26;
            n_geom = _e385;
        }
    }
    let _e386 = blend_1;
    let _e388 = flags;
    let _e393 = flags;
    let _e398 = n_geom;
    let _e399 = view;
    if ((((_e386 == kCoverage) || ((_e388 & kFlagAnimFlag) != 0u)) && ((_e393 & kFlagBillboard) == 0u)) && (dot(_e398, _e399) < 0f)) {
        {
            let _e404 = n_geom;
            n_geom = -(_e404);
        }
    }
    let _e406 = frame;
    if (_e406.sun_color.w >= 0f) {
        let _e411 = frame;
        local_27 = _e411.sun_color.xyz;
    } else {
        local_27 = kSunColour;
    }
    let _e415 = local_27;
    sun_col = _e415;
    let _e417 = frame;
    if (_e417.sun_color.w >= 0f) {
        let _e422 = frame;
        local_28 = _e422.sky_color.xyz;
    } else {
        local_28 = kSkyColour;
    }
    let _e426 = local_28;
    sky_col = _e426;
    let _e428 = frame;
    if (_e428.sun_color.w >= 0f) {
        let _e433 = frame;
        local_29 = _e433.ground_color.xyz;
    } else {
        local_29 = kGroundColour;
    }
    let _e437 = local_29;
    gnd_col = _e437;
    let _e439 = frame;
    if (_e439.track_light_color.w > 0.5f) {
        let _e444 = sun_col;
        let _e445 = frame;
        sun_col = (_e444 * _e445.track_light_color.xyz);
    }
    let _e449 = frame;
    if (_e449.track_dark_color.w > 0.001f) {
        {
            let _e454 = gnd_col;
            let _e455 = frame;
            let _e458 = frame;
            gnd_col = mix(_e454, _e455.track_dark_color.xyz, vec3(clamp(_e458.track_dark_color.w, 0f, 1f)));
        }
    }
    let _e466 = frame;
    if (_e466.sun_color.w >= 0f) {
        let _e471 = frame;
        local_30 = clamp(_e471.sun_color.w, 0f, 1f);
    } else {
        let _e477 = frame;
        local_30 = clamp(_e477.shadow.z, 0f, 1f);
    }
    let _e484 = local_30;
    shadow_scale = _e484;
    let _e503 = v_uv0_1;
    let _e504 = draw;
    uv_b_saved = (_e503 * _e504.tint.zw);
    let _e520 = flags;
    if ((_e520 & kFlagTextured) != 0u) {
        {
            let _e531 = frame;
            hex_global = ((((kEnableHexTiling && (kWorldPassMode != 2i)) && !(kEnvProbe)) && !(kMobileFast)) && (_e531.shadow_bias.z > 0.5f));
            let _e538 = hex_global;
            let _e539 = flags;
            let _e547 = flags;
            if ((_e538 && ((_e539 & 12u) != 0u)) && ((_e547 & 1048608u) == 0u)) {
                {
                    let _e557 = n_geom;
                    let _e558 = up_10;
                    ny_w = smoothstep(0.72f, 0.84f, abs(dot(_e557, _e558)));
                    let _e566 = eye_dist;
                    dist_w = (1f - smoothstep(180f, 220f, f32(_e566)));
                    let _e571 = ny_w;
                    let _e572 = dist_w;
                    hex_blend = (_e571 * _e572);
                }
            }
            let _e574 = hex_blend;
            use_hex = (_e574 > 0.001f);
            let _e577 = v_uv0_1;
            let _e578 = draw;
            uv_a = (_e577 * _e578.tint.xy);
            let _e583 = hex_global;
            if _e583 {
                {
                    let _e584 = uv0_dx_quad;
                    let _e585 = draw;
                    uv_a_dx = (_e584 * _e585.tint.xy);
                    let _e590 = uv0_dy_quad;
                    let _e591 = draw;
                    uv_a_dy = (_e590 * _e591.tint.xy);
                    let _e596 = use_hex;
                    if _e596 {
                        {
                            loop {
                                {
                                    let _e598 = uv_a;
                                    let _e601 = hex_tile_setup(_e598, (&_bw));
                                    hex_a = _e601;
                                    let _e602 = hex_a;
                                    let _e604 = hex_a;
                                    let _e606 = uv_a_dx;
                                    let _e607 = hex_rot_v(_e604.cs1_, _e606);
                                    let _e608 = hex_a;
                                    let _e610 = uv_a_dy;
                                    let _e611 = hex_rot_v(_e608.cs1_, _e610);
                                    let _e612 = textureSampleGrad(albedo_tex, albedo_smp, _e602.uv1_, _e607, _e611);
                                    _c1_ = _e612;
                                    let _e614 = hex_a;
                                    let _e616 = hex_a;
                                    let _e618 = uv_a_dx;
                                    let _e619 = hex_rot_v(_e616.cs2_, _e618);
                                    let _e620 = hex_a;
                                    let _e622 = uv_a_dy;
                                    let _e623 = hex_rot_v(_e620.cs2_, _e622);
                                    let _e624 = textureSampleGrad(albedo_tex, albedo_smp, _e614.uv2_, _e619, _e623);
                                    _c2_ = _e624;
                                    let _e626 = hex_a;
                                    let _e628 = hex_a;
                                    let _e630 = uv_a_dx;
                                    let _e631 = hex_rot_v(_e628.cs3_, _e630);
                                    let _e632 = hex_a;
                                    let _e634 = uv_a_dy;
                                    let _e635 = hex_rot_v(_e632.cs3_, _e634);
                                    let _e636 = textureSampleGrad(albedo_tex, albedo_smp, _e626.uv3_, _e631, _e635);
                                    _c3_ = _e636;
                                    let _e638 = _c1_;
                                    let _e639 = _c2_;
                                    let _e640 = _c3_;
                                    let _e641 = _bw;
                                    let _e642 = hex_tile_weights(_e638, _e639, _e640, _e641);
                                    hex_w_a = _e642;
                                    let _e643 = _c1_;
                                    let _e644 = hex_w_a;
                                    let _e647 = _c2_;
                                    let _e648 = hex_w_a;
                                    let _e652 = _c3_;
                                    let _e653 = hex_w_a;
                                    t_1 = (((_e643 * _e644.x) + (_e647 * _e648.y)) + (_e652 * _e653.z));
                                }
                                if true {
                                    break;
                                }
                            }
                            let _e659 = hex_blend;
                            if (_e659 < 0.999f) {
                                {
                                    let _e662 = uv_a;
                                    let _e663 = uv_a_dx;
                                    let _e664 = uv_a_dy;
                                    let _e665 = textureSampleGrad(albedo_tex, albedo_smp, _e662, _e663, _e664);
                                    let _e666 = t_1;
                                    let _e667 = hex_blend;
                                    t_1 = mix(_e665, _e666, vec4(_e667));
                                }
                            }
                        }
                    } else {
                        {
                            let _e670 = uv_a;
                            let _e671 = uv_a_dx;
                            let _e672 = uv_a_dy;
                            let _e673 = textureSampleGrad(albedo_tex, albedo_smp, _e670, _e671, _e672);
                            t_1 = _e673;
                        }
                    }
                }
            } else {
                {
                    let _e674 = uv_a;
                    let _e675 = textureSample(albedo_tex, albedo_smp, _e674);
                    t_1 = _e675;
                }
            }
            let _e678 = flags;
            if ((kWorldPassMode != 2i) && ((_e678 & 12u) != 0u)) {
                {
                    let _e686 = v_uv0_1;
                    let _e687 = draw;
                    uv_b = (_e686 * _e687.tint.zw);
                    let _e692 = uv_b;
                    uv_b_saved = _e692;
                    let _e694 = hex_global;
                    if _e694 {
                        {
                            let _e695 = uv0_dx_quad;
                            let _e696 = draw;
                            uv_b_dx = (_e695 * _e696.tint.zw);
                            let _e701 = uv0_dy_quad;
                            let _e702 = draw;
                            uv_b_dy = (_e701 * _e702.tint.zw);
                            let _e707 = use_hex;
                            if _e707 {
                                {
                                    loop {
                                        {
                                            let _e709 = uv_b;
                                            let _e712 = hex_tile_setup(_e709, (&_bw_1));
                                            hex_b = _e712;
                                            let _e713 = hex_b;
                                            let _e715 = hex_b;
                                            let _e717 = uv_b_dx;
                                            let _e718 = hex_rot_v(_e715.cs1_, _e717);
                                            let _e719 = hex_b;
                                            let _e721 = uv_b_dy;
                                            let _e722 = hex_rot_v(_e719.cs1_, _e721);
                                            let _e723 = textureSampleGrad(layer_b_tex, layer_b_smp, _e713.uv1_, _e718, _e722);
                                            _c1_1 = _e723;
                                            let _e725 = hex_b;
                                            let _e727 = hex_b;
                                            let _e729 = uv_b_dx;
                                            let _e730 = hex_rot_v(_e727.cs2_, _e729);
                                            let _e731 = hex_b;
                                            let _e733 = uv_b_dy;
                                            let _e734 = hex_rot_v(_e731.cs2_, _e733);
                                            let _e735 = textureSampleGrad(layer_b_tex, layer_b_smp, _e725.uv2_, _e730, _e734);
                                            _c2_1 = _e735;
                                            let _e737 = hex_b;
                                            let _e739 = hex_b;
                                            let _e741 = uv_b_dx;
                                            let _e742 = hex_rot_v(_e739.cs3_, _e741);
                                            let _e743 = hex_b;
                                            let _e745 = uv_b_dy;
                                            let _e746 = hex_rot_v(_e743.cs3_, _e745);
                                            let _e747 = textureSampleGrad(layer_b_tex, layer_b_smp, _e737.uv3_, _e742, _e746);
                                            _c3_1 = _e747;
                                            let _e749 = _c1_1;
                                            let _e750 = _c2_1;
                                            let _e751 = _c3_1;
                                            let _e752 = _bw_1;
                                            let _e753 = hex_tile_weights(_e749, _e750, _e751, _e752);
                                            hex_w_b = _e753;
                                            let _e754 = _c1_1;
                                            let _e755 = hex_w_b;
                                            let _e758 = _c2_1;
                                            let _e759 = hex_w_b;
                                            let _e763 = _c3_1;
                                            let _e764 = hex_w_b;
                                            b_2 = (((_e754 * _e755.x) + (_e758 * _e759.y)) + (_e763 * _e764.z));
                                        }
                                        if true {
                                            break;
                                        }
                                    }
                                    let _e770 = hex_blend;
                                    if (_e770 < 0.999f) {
                                        {
                                            let _e773 = uv_b;
                                            let _e774 = uv_b_dx;
                                            let _e775 = uv_b_dy;
                                            let _e776 = textureSampleGrad(layer_b_tex, layer_b_smp, _e773, _e774, _e775);
                                            let _e777 = b_2;
                                            let _e778 = hex_blend;
                                            b_2 = mix(_e776, _e777, vec4(_e778));
                                        }
                                    }
                                }
                            } else {
                                {
                                    let _e781 = uv_b;
                                    let _e782 = uv_b_dx;
                                    let _e783 = uv_b_dy;
                                    let _e784 = textureSampleGrad(layer_b_tex, layer_b_smp, _e781, _e782, _e783);
                                    b_2 = _e784;
                                }
                            }
                        }
                    } else {
                        {
                            let _e785 = uv_b;
                            let _e786 = textureSample(layer_b_tex, layer_b_smp, _e785);
                            b_2 = _e786;
                        }
                    }
                    let _e787 = flags;
                    if ((_e787 & kFlagSplat) != 0u) {
                        {
                            let _e791 = v_uv1_1;
                            let _e792 = textureSample(splat_map_tex, splat_map_smp, _e791);
                            sp = _e792;
                            let _e794 = sp;
                            layer_b_w = clamp(_e794.x, 0f, 1f);
                            let _e799 = t_1;
                            let _e800 = b_2;
                            let _e801 = layer_b_w;
                            t_1 = mix(_e799, _e800, vec4(_e801));
                            let _e804 = flags;
                            if ((_e804 & kFlagLayerC) != 0u) {
                                {
                                    let _e808 = draw;
                                    tc = unpack2x16float(bitcast<u32>(_e808.params.w));
                                    let _e814 = tc;
                                    if (abs(_e814.x) < 0.0001f) {
                                        let _e820 = draw;
                                        tc.x = _e820.tint.z;
                                    }
                                    let _e823 = tc;
                                    if (abs(_e823.y) < 0.0001f) {
                                        let _e829 = draw;
                                        tc.y = _e829.tint.w;
                                    }
                                    let _e832 = v_uv0_1;
                                    let _e833 = tc;
                                    uv_c = (_e832 * _e833);
                                    let _e837 = hex_global;
                                    if _e837 {
                                        {
                                            let _e838 = uv0_dx_quad;
                                            let _e839 = tc;
                                            uv_c_dx = (_e838 * _e839);
                                            let _e842 = uv0_dy_quad;
                                            let _e843 = tc;
                                            uv_c_dy = (_e842 * _e843);
                                            let _e846 = use_hex;
                                            if _e846 {
                                                {
                                                    loop {
                                                        {
                                                            loop {
                                                                {
                                                                    let _e850 = uv_c;
                                                                    let _e853 = hex_tile_setup(_e850, (&_bw_2));
                                                                    _hs = _e853;
                                                                    let _e854 = _hs;
                                                                    let _e856 = _hs;
                                                                    let _e858 = uv_c_dx;
                                                                    let _e859 = hex_rot_v(_e856.cs1_, _e858);
                                                                    let _e860 = _hs;
                                                                    let _e862 = uv_c_dy;
                                                                    let _e863 = hex_rot_v(_e860.cs1_, _e862);
                                                                    let _e864 = textureSampleGrad(layer_c_tex, layer_c_smp, _e854.uv1_, _e859, _e863);
                                                                    _c1_2 = _e864;
                                                                    let _e866 = _hs;
                                                                    let _e868 = _hs;
                                                                    let _e870 = uv_c_dx;
                                                                    let _e871 = hex_rot_v(_e868.cs2_, _e870);
                                                                    let _e872 = _hs;
                                                                    let _e874 = uv_c_dy;
                                                                    let _e875 = hex_rot_v(_e872.cs2_, _e874);
                                                                    let _e876 = textureSampleGrad(layer_c_tex, layer_c_smp, _e866.uv2_, _e871, _e875);
                                                                    _c2_2 = _e876;
                                                                    let _e878 = _hs;
                                                                    let _e880 = _hs;
                                                                    let _e882 = uv_c_dx;
                                                                    let _e883 = hex_rot_v(_e880.cs3_, _e882);
                                                                    let _e884 = _hs;
                                                                    let _e886 = uv_c_dy;
                                                                    let _e887 = hex_rot_v(_e884.cs3_, _e886);
                                                                    let _e888 = textureSampleGrad(layer_c_tex, layer_c_smp, _e878.uv3_, _e883, _e887);
                                                                    _c3_2 = _e888;
                                                                    let _e890 = _c1_2;
                                                                    let _e891 = _c2_2;
                                                                    let _e892 = _c3_2;
                                                                    let _e893 = _bw_2;
                                                                    let _e894 = hex_tile_weights(_e890, _e891, _e892, _e893);
                                                                    _hw = _e894;
                                                                    let _e895 = _c1_2;
                                                                    let _e896 = _hw;
                                                                    let _e899 = _c2_2;
                                                                    let _e900 = _hw;
                                                                    let _e904 = _c3_2;
                                                                    let _e905 = _hw;
                                                                    c_11 = (((_e895 * _e896.x) + (_e899 * _e900.y)) + (_e904 * _e905.z));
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
                                                    let _e913 = hex_blend;
                                                    if (_e913 < 0.999f) {
                                                        {
                                                            let _e916 = uv_c;
                                                            let _e917 = uv_c_dx;
                                                            let _e918 = uv_c_dy;
                                                            let _e919 = textureSampleGrad(layer_c_tex, layer_c_smp, _e916, _e917, _e918);
                                                            let _e920 = c_11;
                                                            let _e921 = hex_blend;
                                                            c_11 = mix(_e919, _e920, vec4(_e921));
                                                        }
                                                    }
                                                }
                                            } else {
                                                {
                                                    let _e924 = uv_c;
                                                    let _e925 = uv_c_dx;
                                                    let _e926 = uv_c_dy;
                                                    let _e927 = textureSampleGrad(layer_c_tex, layer_c_smp, _e924, _e925, _e926);
                                                    c_11 = _e927;
                                                }
                                            }
                                        }
                                    } else {
                                        {
                                            let _e928 = uv_c;
                                            let _e929 = textureSample(layer_c_tex, layer_c_smp, _e928);
                                            c_11 = _e929;
                                        }
                                    }
                                    let _e930 = sp;
                                    let _e932 = c_11;
                                    wc = clamp((_e930.y * _e932.w), 0f, 1f);
                                    let _e939 = wc;
                                    layer_c_w = _e939;
                                    let _e940 = t_1;
                                    let _e941 = c_11;
                                    let _e942 = wc;
                                    t_1 = mix(_e940, _e941, vec4(_e942));
                                }
                            }
                        }
                    } else {
                        {
                            let _e949 = eye_dist;
                            let _e954 = flags;
                            let _e959 = flags;
                            if (((!(kEnvProbe) && (!(kMobileFast) || (_e949 < 50f))) && ((_e954 & kFlagRoad) != 0u)) && ((_e959 & kFlagRoadNoise) != 0u)) {
                                {
                                    let _e964 = v_uv0_1;
                                    let _e967 = textureSample(splat_map_tex, splat_map_smp, (_e964 * 0.5f));
                                    road_noise_luma = dot(_e967.xyz, vec3<f32>(0.299f, 0.587f, 0.114f));
                                    let _e974 = road_noise_luma;
                                    noise_edge = ((_e974 - 0.5f) * 0.3f);
                                }
                            }
                            let _e979 = v_colour_1;
                            raw_b = clamp(_e979.x, 0f, 1f);
                            let _e987 = raw_b;
                            let _e992 = raw_b;
                            edge_mask_b = (smoothstep(0f, 0.12f, _e987) * (1f - smoothstep(0.88f, 1f, _e992)));
                            let _e997 = raw_b;
                            let _e998 = noise_edge;
                            let _e999 = edge_mask_b;
                            layer_b_w = clamp((_e997 + (_e998 * _e999)), 0f, 1f);
                            let _e1005 = t_1;
                            let _e1006 = b_2;
                            let _e1007 = layer_b_w;
                            t_1 = mix(_e1005, _e1006, vec4(_e1007));
                            let _e1010 = flags;
                            if ((_e1010 & kFlagLayerC) != 0u) {
                                {
                                    let _e1014 = draw;
                                    tc_1 = unpack2x16float(bitcast<u32>(_e1014.params.w));
                                    let _e1020 = tc_1;
                                    if (abs(_e1020.x) < 0.0001f) {
                                        let _e1026 = draw;
                                        tc_1.x = _e1026.tint.z;
                                    }
                                    let _e1029 = tc_1;
                                    if (abs(_e1029.y) < 0.0001f) {
                                        let _e1035 = draw;
                                        tc_1.y = _e1035.tint.w;
                                    }
                                    let _e1038 = v_uv0_1;
                                    let _e1039 = tc_1;
                                    uv_c_1 = (_e1038 * _e1039);
                                    let _e1043 = hex_global;
                                    if _e1043 {
                                        {
                                            let _e1044 = uv0_dx_quad;
                                            let _e1045 = tc_1;
                                            uv_c_dx_1 = (_e1044 * _e1045);
                                            let _e1048 = uv0_dy_quad;
                                            let _e1049 = tc_1;
                                            uv_c_dy_1 = (_e1048 * _e1049);
                                            let _e1052 = use_hex;
                                            if _e1052 {
                                                {
                                                    loop {
                                                        {
                                                            loop {
                                                                {
                                                                    let _e1056 = uv_c_1;
                                                                    let _e1059 = hex_tile_setup(_e1056, (&_bw_3));
                                                                    _hs_1 = _e1059;
                                                                    let _e1060 = _hs_1;
                                                                    let _e1062 = _hs_1;
                                                                    let _e1064 = uv_c_dx_1;
                                                                    let _e1065 = hex_rot_v(_e1062.cs1_, _e1064);
                                                                    let _e1066 = _hs_1;
                                                                    let _e1068 = uv_c_dy_1;
                                                                    let _e1069 = hex_rot_v(_e1066.cs1_, _e1068);
                                                                    let _e1070 = textureSampleGrad(layer_c_tex, layer_c_smp, _e1060.uv1_, _e1065, _e1069);
                                                                    _c1_3 = _e1070;
                                                                    let _e1072 = _hs_1;
                                                                    let _e1074 = _hs_1;
                                                                    let _e1076 = uv_c_dx_1;
                                                                    let _e1077 = hex_rot_v(_e1074.cs2_, _e1076);
                                                                    let _e1078 = _hs_1;
                                                                    let _e1080 = uv_c_dy_1;
                                                                    let _e1081 = hex_rot_v(_e1078.cs2_, _e1080);
                                                                    let _e1082 = textureSampleGrad(layer_c_tex, layer_c_smp, _e1072.uv2_, _e1077, _e1081);
                                                                    _c2_3 = _e1082;
                                                                    let _e1084 = _hs_1;
                                                                    let _e1086 = _hs_1;
                                                                    let _e1088 = uv_c_dx_1;
                                                                    let _e1089 = hex_rot_v(_e1086.cs3_, _e1088);
                                                                    let _e1090 = _hs_1;
                                                                    let _e1092 = uv_c_dy_1;
                                                                    let _e1093 = hex_rot_v(_e1090.cs3_, _e1092);
                                                                    let _e1094 = textureSampleGrad(layer_c_tex, layer_c_smp, _e1084.uv3_, _e1089, _e1093);
                                                                    _c3_3 = _e1094;
                                                                    let _e1096 = _c1_3;
                                                                    let _e1097 = _c2_3;
                                                                    let _e1098 = _c3_3;
                                                                    let _e1099 = _bw_3;
                                                                    let _e1100 = hex_tile_weights(_e1096, _e1097, _e1098, _e1099);
                                                                    _hw_1 = _e1100;
                                                                    let _e1101 = _c1_3;
                                                                    let _e1102 = _hw_1;
                                                                    let _e1105 = _c2_3;
                                                                    let _e1106 = _hw_1;
                                                                    let _e1110 = _c3_3;
                                                                    let _e1111 = _hw_1;
                                                                    c_12 = (((_e1101 * _e1102.x) + (_e1105 * _e1106.y)) + (_e1110 * _e1111.z));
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
                                                    let _e1119 = hex_blend;
                                                    if (_e1119 < 0.999f) {
                                                        {
                                                            let _e1122 = uv_c_1;
                                                            let _e1123 = uv_c_dx_1;
                                                            let _e1124 = uv_c_dy_1;
                                                            let _e1125 = textureSampleGrad(layer_c_tex, layer_c_smp, _e1122, _e1123, _e1124);
                                                            let _e1126 = c_12;
                                                            let _e1127 = hex_blend;
                                                            c_12 = mix(_e1125, _e1126, vec4(_e1127));
                                                        }
                                                    }
                                                }
                                            } else {
                                                {
                                                    let _e1130 = uv_c_1;
                                                    let _e1131 = uv_c_dx_1;
                                                    let _e1132 = uv_c_dy_1;
                                                    let _e1133 = textureSampleGrad(layer_c_tex, layer_c_smp, _e1130, _e1131, _e1132);
                                                    c_12 = _e1133;
                                                }
                                            }
                                        }
                                    } else {
                                        {
                                            let _e1134 = uv_c_1;
                                            let _e1135 = textureSample(layer_c_tex, layer_c_smp, _e1134);
                                            c_12 = _e1135;
                                        }
                                    }
                                    let _e1136 = v_colour_1;
                                    raw_c = clamp(_e1136.y, 0f, 1f);
                                    let _e1144 = raw_c;
                                    let _e1149 = raw_c;
                                    edge_mask_c = (smoothstep(0f, 0.12f, _e1144) * (1f - smoothstep(0.88f, 1f, _e1149)));
                                    let _e1154 = raw_c;
                                    let _e1155 = noise_edge;
                                    let _e1156 = edge_mask_c;
                                    layer_c_w = clamp((_e1154 + (_e1155 * _e1156)), 0f, 1f);
                                    let _e1162 = t_1;
                                    let _e1163 = c_12;
                                    let _e1164 = layer_c_w;
                                    t_1 = mix(_e1162, _e1163, vec4(_e1164));
                                }
                            }
                        }
                    }
                }
            }
            let _e1171 = flags;
            if (((kWorldPassMode != 2i) && !(kEnvProbe)) && ((_e1171 & kFlagRoad) != 0u)) {
                {
                    let _e1176 = flags;
                    let _e1181 = eye_dist;
                    if (((_e1176 & kFlagRoadNoise) != 0u) && (!(kMobileFast) || (_e1181 < 50f))) {
                        {
                            let _e1186 = road_noise_luma;
                            if (_e1186 >= 0f) {
                                let _e1189 = road_noise_luma;
                                local_31 = _e1189;
                            } else {
                                let _e1190 = v_uv0_1;
                                let _e1193 = textureSample(splat_map_tex, splat_map_smp, (_e1190 * 0.5f));
                                local_31 = dot(_e1193.xyz, vec3<f32>(0.299f, 0.587f, 0.114f));
                            }
                            let _e1201 = local_31;
                            rn_spec = _e1201;
                            let _e1203 = road_spec_mod;
                            let _e1206 = rn_spec;
                            road_spec_mod = (_e1203 * mix(0.88f, 1.12f, _e1206));
                        }
                    }
                    let _e1209 = flags;
                    let _e1214 = eye_dist;
                    if (((_e1209 & kFlagRoadModulate) != 0u) && (!(kMobileFast) || (_e1214 < 85f))) {
                        {
                            let _e1219 = v_uv1_1;
                            let _e1220 = textureSample(spec_map_tex, spec_map_smp, _e1219);
                            r_mod = _e1220.xyz;
                            let _e1223 = t_1;
                            let _e1225 = t_1;
                            let _e1231 = r_mod;
                            let _e1238 = (_e1225.xyz * clamp(mix(vec3(0.82f), vec3(1.16f), _e1231), vec3(0.75f), vec3(1.22f)));
                            t_1.x = _e1238.x;
                            t_1.y = _e1238.y;
                            t_1.z = _e1238.z;
                            let _e1245 = road_spec_mod;
                            let _e1248 = r_mod;
                            road_spec_mod = (_e1245 * mix(0.86f, 1.14f, dot(_e1248, vec3(0.3333f))));
                        }
                    }
                }
            }
            let _e1254 = flags;
            if ((_e1254 & kFlagVertexLit) != 0u) {
                {
                    let _e1258 = v_colour_1;
                    vc = max(_e1258.xyz, vec3(0f));
                    let _e1264 = t_1;
                    let _e1266 = t_1;
                    if kMobileFast {
                        let _e1268 = vc;
                        let _e1269 = vc;
                        local_32 = (_e1268 * _e1269);
                    } else {
                        let _e1271 = vc;
                        local_32 = pow(_e1271, vec3(2.2f));
                    }
                    let _e1276 = local_32;
                    let _e1277 = (_e1266.xyz * _e1276);
                    t_1.x = _e1277.x;
                    t_1.y = _e1277.y;
                    t_1.z = _e1277.z;
                }
            }
        }
    } else {
        let _e1284 = flags;
        if ((_e1284 & kFlagVertexLit) != 0u) {
            {
                let _e1288 = v_colour_1;
                vc_1 = max(_e1288.xyz, vec3(0f));
                if kMobileFast {
                    let _e1294 = vc_1;
                    let _e1295 = vc_1;
                    local_33 = (_e1294 * _e1295);
                } else {
                    let _e1297 = vc_1;
                    local_33 = pow(_e1297, vec3(2.2f));
                }
                let _e1302 = local_33;
                let _e1303 = draw;
                let _e1306 = (_e1302 * _e1303.tint.xyz);
                let _e1307 = v_colour_1;
                t_1 = vec4<f32>(_e1306.x, _e1306.y, _e1306.z, _e1307.w);
            }
        } else {
            {
                let _e1313 = draw;
                let _e1315 = _e1313.tint.xyz;
                t_1 = vec4<f32>(_e1315.x, _e1315.y, _e1315.z, 1f);
            }
        }
    }
    let _e1321 = n_geom;
    n_14 = _e1321;
    let _e1328 = flags;
    let _e1333 = flags;
    let _e1338 = flags;
    let _e1346 = flags;
    if (((((!(kEnvProbe) && !(kMobileFast)) && ((_e1328 & kFlagNormalMap) != 0u)) && ((_e1333 & kFlagBillboard) == 0u)) && ((_e1338 & 12u) != 0u)) && ((_e1346 & kFlagRoadModulate) == 0u)) {
        {
            let _e1351 = flags;
            let _e1358 = flags;
            explicit_norm_b = (((_e1351 & 1081344u) == 0u) && ((_e1358 & kFlagWaterNormalB) != 0u));
            let _e1364 = explicit_norm_b;
            if _e1364 {
                {
                    spec_slot_is_norm_b = true;
                }
            } else {
                let _e1366 = flags;
                if ((_e1366 & kFlagSpecMap) != 0u) {
                    {
                        let _e1373 = textureSampleLevel(spec_map_tex, spec_map_smp, vec2(0.5f), 10f);
                        sp_avg = _e1373;
                        let _e1375 = sp_avg;
                        let _e1379 = sp_avg;
                        let _e1384 = sp_avg;
                        let _e1392 = sp_avg;
                        if ((((_e1375.z < 0.001f) && (_e1379.w > 0.995f)) && (abs((_e1384.x - 0.5f)) < 0.2f)) && (abs((_e1392.y - 0.5f)) < 0.2f)) {
                            {
                                spec_slot_is_norm_b = true;
                            }
                        }
                    }
                }
            }
        }
    }
    let _e1402 = flags;
    let _e1407 = flags;
    let _e1412 = draw;
    if (((!(kEnvProbe) && ((_e1402 & kFlagNormalMap) != 0u)) && ((_e1407 & kFlagBillboard) == 0u)) && (_e1412.params.z < 0.5f)) {
        {
            if kMobileFast {
                let _e1418 = flags;
                if ((_e1418 & kFlagRoad) != 0u) {
                    local_34 = 24f;
                } else {
                    local_34 = 22f;
                }
                let _e1425 = local_34;
                local_36 = _e1425;
            } else {
                let _e1426 = flags;
                if ((_e1426 & kFlagRoad) != 0u) {
                    local_35 = 95f;
                } else {
                    local_35 = 75f;
                }
                let _e1433 = local_35;
                local_36 = _e1433;
            }
            let _e1435 = local_36;
            nm_near = _e1435;
            if kMobileFast {
                let _e1437 = flags;
                if ((_e1437 & kFlagRoad) != 0u) {
                    local_37 = 44f;
                } else {
                    local_37 = 40f;
                }
                let _e1444 = local_37;
                local_39 = _e1444;
            } else {
                let _e1445 = flags;
                if ((_e1445 & kFlagRoad) != 0u) {
                    local_38 = 165f;
                } else {
                    local_38 = 130f;
                }
                let _e1452 = local_38;
                local_39 = _e1452;
            }
            let _e1454 = local_39;
            nm_far = _e1454;
            let _e1457 = nm_near;
            let _e1458 = nm_far;
            let _e1459 = eye_dist;
            fade_nm = (1f - smoothstep(_e1457, _e1458, _e1459));
            let _e1463 = fade_nm;
            if (_e1463 > 0.001f) {
                {
                    let _e1471 = frame;
                    hex_global_nm = (((kEnableHexTiling && (kWorldPassMode != 2i)) && !(kMobileFast)) && (_e1471.shadow_bias.z > 0.5f));
                    let _e1478 = v_uv0_1;
                    let _e1479 = draw;
                    nm_uv = (_e1478 * _e1479.tint.xy);
                    if kMobileFast {
                        let _e1484 = v_position_1;
                        let _e1485 = dpdx(_e1484);
                        local_40 = _e1485;
                    } else {
                        let _e1486 = dp1_quad;
                        local_40 = _e1486;
                    }
                    let _e1488 = local_40;
                    nm_dp1_ = _e1488;
                    if kMobileFast {
                        let _e1490 = v_position_1;
                        let _e1491 = dpdy(_e1490);
                        local_41 = _e1491;
                    } else {
                        let _e1492 = dp2_quad;
                        local_41 = _e1492;
                    }
                    let _e1494 = local_41;
                    nm_dp2_ = _e1494;
                    if kMobileFast {
                        let _e1496 = v_uv0_1;
                        let _e1497 = dpdx(_e1496);
                        local_42 = _e1497;
                    } else {
                        let _e1498 = uv0_dx_quad;
                        local_42 = _e1498;
                    }
                    let _e1500 = local_42;
                    let _e1501 = draw;
                    nm_dx = (_e1500 * _e1501.tint.xy);
                    if kMobileFast {
                        let _e1506 = v_uv0_1;
                        let _e1507 = dpdy(_e1506);
                        local_43 = _e1507;
                    } else {
                        let _e1508 = uv0_dy_quad;
                        local_43 = _e1508;
                    }
                    let _e1510 = local_43;
                    let _e1511 = draw;
                    nm_dy = (_e1510 * _e1511.tint.xy);
                    let _e1517 = hex_global_nm;
                    if _e1517 {
                        {
                            let _e1518 = use_hex;
                            if _e1518 {
                                {
                                    loop {
                                        {
                                            let _e1519 = hex_a;
                                            let _e1521 = hex_a;
                                            let _e1523 = hex_a;
                                            let _e1525 = nm_dx;
                                            let _e1526 = hex_rot_v(_e1523.cs1_, _e1525);
                                            let _e1527 = hex_a;
                                            let _e1529 = nm_dy;
                                            let _e1530 = hex_rot_v(_e1527.cs1_, _e1529);
                                            let _e1531 = textureSampleGrad(normal_map_tex, normal_map_smp, _e1521.uv1_, _e1526, _e1530);
                                            let _e1538 = hex_rot_t(_e1519.cs1_, ((_e1531.xy * 2f) - vec2(1f)));
                                            _n1_ = _e1538;
                                            let _e1540 = hex_a;
                                            let _e1542 = hex_a;
                                            let _e1544 = hex_a;
                                            let _e1546 = nm_dx;
                                            let _e1547 = hex_rot_v(_e1544.cs2_, _e1546);
                                            let _e1548 = hex_a;
                                            let _e1550 = nm_dy;
                                            let _e1551 = hex_rot_v(_e1548.cs2_, _e1550);
                                            let _e1552 = textureSampleGrad(normal_map_tex, normal_map_smp, _e1542.uv2_, _e1547, _e1551);
                                            let _e1559 = hex_rot_t(_e1540.cs2_, ((_e1552.xy * 2f) - vec2(1f)));
                                            _n2_ = _e1559;
                                            let _e1561 = hex_a;
                                            let _e1563 = hex_a;
                                            let _e1565 = hex_a;
                                            let _e1567 = nm_dx;
                                            let _e1568 = hex_rot_v(_e1565.cs3_, _e1567);
                                            let _e1569 = hex_a;
                                            let _e1571 = nm_dy;
                                            let _e1572 = hex_rot_v(_e1569.cs3_, _e1571);
                                            let _e1573 = textureSampleGrad(normal_map_tex, normal_map_smp, _e1563.uv3_, _e1568, _e1572);
                                            let _e1580 = hex_rot_t(_e1561.cs3_, ((_e1573.xy * 2f) - vec2(1f)));
                                            _n3_ = _e1580;
                                            let _e1582 = _n1_;
                                            let _e1583 = hex_w_a;
                                            let _e1586 = _n2_;
                                            let _e1587 = hex_w_a;
                                            let _e1591 = _n3_;
                                            let _e1592 = hex_w_a;
                                            nm_dxy = (((_e1582 * _e1583.x) + (_e1586 * _e1587.y)) + (_e1591 * _e1592.z));
                                        }
                                        if true {
                                            break;
                                        }
                                    }
                                    let _e1598 = hex_blend;
                                    if (_e1598 < 0.999f) {
                                        {
                                            let _e1601 = nm_uv;
                                            let _e1602 = nm_dx;
                                            let _e1603 = nm_dy;
                                            let _e1604 = textureSampleGrad(normal_map_tex, normal_map_smp, _e1601, _e1602, _e1603);
                                            let _e1611 = nm_dxy;
                                            let _e1612 = hex_blend;
                                            nm_dxy = mix(((_e1604.xy * 2f) - vec2(1f)), _e1611, vec2(_e1612));
                                        }
                                    }
                                }
                            } else {
                                {
                                    let _e1615 = nm_uv;
                                    let _e1616 = nm_dx;
                                    let _e1617 = nm_dy;
                                    let _e1618 = textureSampleGrad(normal_map_tex, normal_map_smp, _e1615, _e1616, _e1617);
                                    nm_dxy = ((_e1618.xy * 2f) - vec2(1f));
                                }
                            }
                        }
                    } else {
                        {
                            if kMobileFast {
                                let _e1625 = nm_uv;
                                let _e1626 = textureSample(normal_map_tex, normal_map_smp, _e1625);
                                local_44 = _e1626.xy;
                            } else {
                                let _e1628 = nm_uv;
                                let _e1629 = nm_dx;
                                let _e1630 = nm_dy;
                                let _e1631 = textureSampleGrad(normal_map_tex, normal_map_smp, _e1628, _e1629, _e1630);
                                local_44 = _e1631.xy;
                            }
                            let _e1634 = local_44;
                            nm_dxy = ((_e1634 * 2f) - vec2(1f));
                        }
                    }
                    let _e1640 = n_geom;
                    let _e1641 = nm_dp1_;
                    let _e1642 = nm_dp2_;
                    let _e1643 = nm_dx;
                    let _e1644 = nm_dy;
                    let _e1645 = nm_dxy;
                    let _e1646 = perturb_normal_dxy_dp_duv(_e1640, _e1641, _e1642, _e1643, _e1644, _e1645);
                    np = _e1646;
                    let _e1650 = spec_slot_is_norm_b;
                    let _e1651 = layer_b_w;
                    if (_e1650 && (_e1651 > 0.01f)) {
                        {
                            let _e1655 = uv0_dx_quad;
                            let _e1656 = draw;
                            sb_dx = (_e1655 * _e1656.tint.zw);
                            let _e1661 = uv0_dy_quad;
                            let _e1662 = draw;
                            sb_dy = (_e1661 * _e1662.tint.zw);
                            let _e1668 = hex_global_nm;
                            let _e1669 = use_hex;
                            if (_e1668 && _e1669) {
                                {
                                    loop {
                                        {
                                            let _e1671 = hex_b;
                                            let _e1673 = hex_b;
                                            let _e1675 = hex_b;
                                            let _e1677 = sb_dx;
                                            let _e1678 = hex_rot_v(_e1675.cs1_, _e1677);
                                            let _e1679 = hex_b;
                                            let _e1681 = sb_dy;
                                            let _e1682 = hex_rot_v(_e1679.cs1_, _e1681);
                                            let _e1683 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1673.uv1_, _e1678, _e1682);
                                            let _e1690 = hex_rot_t(_e1671.cs1_, ((_e1683.xy * 2f) - vec2(1f)));
                                            _n1_1 = _e1690;
                                            let _e1692 = hex_b;
                                            let _e1694 = hex_b;
                                            let _e1696 = hex_b;
                                            let _e1698 = sb_dx;
                                            let _e1699 = hex_rot_v(_e1696.cs2_, _e1698);
                                            let _e1700 = hex_b;
                                            let _e1702 = sb_dy;
                                            let _e1703 = hex_rot_v(_e1700.cs2_, _e1702);
                                            let _e1704 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1694.uv2_, _e1699, _e1703);
                                            let _e1711 = hex_rot_t(_e1692.cs2_, ((_e1704.xy * 2f) - vec2(1f)));
                                            _n2_1 = _e1711;
                                            let _e1713 = hex_b;
                                            let _e1715 = hex_b;
                                            let _e1717 = hex_b;
                                            let _e1719 = sb_dx;
                                            let _e1720 = hex_rot_v(_e1717.cs3_, _e1719);
                                            let _e1721 = hex_b;
                                            let _e1723 = sb_dy;
                                            let _e1724 = hex_rot_v(_e1721.cs3_, _e1723);
                                            let _e1725 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1715.uv3_, _e1720, _e1724);
                                            let _e1732 = hex_rot_t(_e1713.cs3_, ((_e1725.xy * 2f) - vec2(1f)));
                                            _n3_1 = _e1732;
                                            let _e1734 = _n1_1;
                                            let _e1735 = hex_w_b;
                                            let _e1738 = _n2_1;
                                            let _e1739 = hex_w_b;
                                            let _e1743 = _n3_1;
                                            let _e1744 = hex_w_b;
                                            nm_b_dxy = (((_e1734 * _e1735.x) + (_e1738 * _e1739.y)) + (_e1743 * _e1744.z));
                                        }
                                        if true {
                                            break;
                                        }
                                    }
                                    let _e1750 = hex_blend;
                                    if (_e1750 < 0.999f) {
                                        {
                                            let _e1753 = uv_b_saved;
                                            let _e1754 = sb_dx;
                                            let _e1755 = sb_dy;
                                            let _e1756 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1753, _e1754, _e1755);
                                            let _e1763 = nm_b_dxy;
                                            let _e1764 = hex_blend;
                                            nm_b_dxy = mix(((_e1756.xy * 2f) - vec2(1f)), _e1763, vec2(_e1764));
                                        }
                                    }
                                }
                            } else {
                                {
                                    let _e1767 = uv_b_saved;
                                    let _e1768 = sb_dx;
                                    let _e1769 = sb_dy;
                                    let _e1770 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1767, _e1768, _e1769);
                                    nm_b_dxy = ((_e1770.xy * 2f) - vec2(1f));
                                }
                            }
                            let _e1777 = n_geom;
                            let _e1778 = dp1_quad;
                            let _e1779 = dp2_quad;
                            let _e1780 = sb_dx;
                            let _e1781 = sb_dy;
                            let _e1782 = nm_b_dxy;
                            let _e1783 = perturb_normal_dxy_dp_duv(_e1777, _e1778, _e1779, _e1780, _e1781, _e1782);
                            np_b = _e1783;
                            let _e1785 = np;
                            np_h0_ = _e1785;
                            let _e1787 = np_b;
                            np_h1_ = _e1787;
                            let _e1789 = np_h0_;
                            let _e1790 = np_h1_;
                            let _e1791 = layer_b_w;
                            np_m = mix(_e1789, _e1790, vec3(_e1791));
                            let _e1795 = np_m;
                            let _e1796 = np_m;
                            np_l2_ = dot(_e1795, _e1796);
                            let _e1799 = np_l2_;
                            if (_e1799 > 0.000001f) {
                                let _e1802 = np_m;
                                let _e1803 = np_l2_;
                                local_45 = vec3<f32>((_e1802 * inverseSqrt(_e1803)));
                            } else {
                                let _e1807 = n_geom;
                                local_45 = _e1807;
                            }
                            let _e1809 = local_45;
                            np = _e1809;
                        }
                    }
                    let _e1810 = spec_slot_is_norm_b;
                    let _e1812 = flags;
                    let _e1817 = layer_b_w;
                    let _e1820 = layer_c_w;
                    if ((!(_e1810) && ((_e1812 & kFlagRoad) != 0u)) && ((_e1817 > 0.01f) || (_e1820 > 0.01f))) {
                        {
                            let _e1825 = nm_strength;
                            let _e1828 = layer_b_w;
                            let _e1832 = layer_c_w;
                            nm_strength = (_e1825 * (mix(1f, 0.58f, _e1828) * mix(1f, 0.45f, _e1832)));
                        }
                    }
                    let _e1836 = n_geom;
                    n_h0_ = _e1836;
                    let _e1838 = np;
                    n_h1_ = _e1838;
                    let _e1840 = n_h0_;
                    let _e1841 = n_h1_;
                    let _e1842 = fade_nm;
                    let _e1843 = nm_strength;
                    n_m = mix(_e1840, _e1841, vec3((_e1842 * _e1843)));
                    let _e1848 = n_m;
                    let _e1849 = n_m;
                    n_l2_ = dot(_e1848, _e1849);
                    let _e1852 = n_l2_;
                    if (_e1852 > 0.000001f) {
                        let _e1855 = n_m;
                        let _e1856 = n_l2_;
                        local_46 = vec3<f32>((_e1855 * inverseSqrt(_e1856)));
                    } else {
                        let _e1860 = n_geom;
                        local_46 = _e1860;
                    }
                    let _e1862 = local_46;
                    n_14 = _e1862;
                }
            }
        }
    }
    let _e1866 = flags;
    let _e1871 = spec_slot_is_norm_b;
    let _e1874 = flags;
    let _e1879 = flags;
    let _e1887 = flags;
    let _e1895 = flags;
    let _e1900 = eye_dist;
    has_real_spec = (((((!(kEnvProbe) && ((_e1866 & kFlagSpecMap) != 0u)) && !(_e1871)) && ((_e1874 & kFlagBillboard) == 0u)) && !(((kMobileFast && ((_e1879 & 12u) != 0u)) && ((_e1887 & kFlagNormalMap) != 0u)))) && ((!(kMobileFast) || ((_e1895 & kFlagRoad) != 0u)) || (_e1900 < 48f)));
    let _e1906 = has_real_spec;
    if _e1906 {
        {
            let _e1907 = v_uv0_1;
            let _e1908 = draw;
            sp_uv = (_e1907 * _e1908.tint.xy);
            let _e1913 = uv0_dx_quad;
            let _e1914 = draw;
            sp_dx = (_e1913 * _e1914.tint.xy);
            let _e1919 = uv0_dy_quad;
            let _e1920 = draw;
            sp_dy = (_e1919 * _e1920.tint.xy);
            let _e1928 = frame;
            let _e1934 = use_hex;
            if (((kEnableHexTiling && !(kMobileFast)) && (_e1928.shadow_bias.z > 0.5f)) && _e1934) {
                {
                    loop {
                        {
                            let _e1936 = hex_a;
                            let _e1938 = hex_a;
                            let _e1940 = sp_dx;
                            let _e1941 = hex_rot_v(_e1938.cs1_, _e1940);
                            let _e1942 = hex_a;
                            let _e1944 = sp_dy;
                            let _e1945 = hex_rot_v(_e1942.cs1_, _e1944);
                            let _e1946 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1936.uv1_, _e1941, _e1945);
                            _s1_ = _e1946;
                            let _e1948 = hex_a;
                            let _e1950 = hex_a;
                            let _e1952 = sp_dx;
                            let _e1953 = hex_rot_v(_e1950.cs2_, _e1952);
                            let _e1954 = hex_a;
                            let _e1956 = sp_dy;
                            let _e1957 = hex_rot_v(_e1954.cs2_, _e1956);
                            let _e1958 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1948.uv2_, _e1953, _e1957);
                            _s2_ = _e1958;
                            let _e1960 = hex_a;
                            let _e1962 = hex_a;
                            let _e1964 = sp_dx;
                            let _e1965 = hex_rot_v(_e1962.cs3_, _e1964);
                            let _e1966 = hex_a;
                            let _e1968 = sp_dy;
                            let _e1969 = hex_rot_v(_e1966.cs3_, _e1968);
                            let _e1970 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1960.uv3_, _e1965, _e1969);
                            _s3_ = _e1970;
                            let _e1972 = _s1_;
                            let _e1973 = hex_w_a;
                            let _e1976 = _s2_;
                            let _e1977 = hex_w_a;
                            let _e1981 = _s3_;
                            let _e1982 = hex_w_a;
                            sp_sample = (((_e1972 * _e1973.x) + (_e1976 * _e1977.y)) + (_e1981 * _e1982.z));
                        }
                        if true {
                            break;
                        }
                    }
                    let _e1988 = hex_blend;
                    if (_e1988 < 0.999f) {
                        {
                            let _e1991 = sp_uv;
                            let _e1992 = sp_dx;
                            let _e1993 = sp_dy;
                            let _e1994 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1991, _e1992, _e1993);
                            let _e1995 = sp_sample;
                            let _e1996 = hex_blend;
                            sp_sample = mix(_e1994, _e1995, vec4(_e1996));
                        }
                    }
                }
            } else {
                {
                    if kMobileFast {
                        let _e1999 = sp_uv;
                        let _e2000 = textureSample(spec_map_tex, spec_map_smp, _e1999);
                        local_47 = _e2000;
                    } else {
                        let _e2001 = sp_uv;
                        let _e2002 = sp_dx;
                        let _e2003 = sp_dy;
                        let _e2004 = textureSampleGrad(spec_map_tex, spec_map_smp, _e2001, _e2002, _e2003);
                        local_47 = _e2004;
                    }
                    let _e2006 = local_47;
                    sp_sample = _e2006;
                }
            }
            let _e2007 = sp_sample;
            spec_mask = dot(_e2007.xyz, vec3(0.3333f));
        }
    }
    let _e2018 = flags;
    if ((_e2018 & 1097776u) == 0u) {
        {
            let _e2031 = draw;
            lmp = unpack2x16float(bitcast<u32>(_e2031.params.w));
            let _e2037 = lmp;
            let _e2042 = lmp;
            if ((_e2037.y < -0.01f) && (_e2042.y >= -4.5f)) {
                {
                    let _e2048 = lmp;
                    refl_strength = -(_e2048.y);
                    let _e2051 = flags;
                    let _e2055 = lmp;
                    let _e2060 = lmp;
                    if ((((_e2051 & kFlagLightMap) != 0u) && (_e2055.x > 0.01f)) && (_e2060.x <= 6f)) {
                        let _e2065 = lmp;
                        lm_scale = _e2065.x;
                    }
                }
            } else {
                let _e2067 = flags;
                let _e2071 = lmp;
                let _e2076 = lmp;
                if ((((_e2067 & kFlagLightMap) != 0u) && (_e2071.x > 0.01f)) && (_e2076.x <= 6f)) {
                    {
                        let _e2081 = lmp;
                        lm_scale = _e2081.x;
                        let _e2083 = lmp;
                        let _e2087 = lmp;
                        if ((_e2083.y >= 0f) && (_e2087.y <= 0.5f)) {
                            let _e2092 = lmp;
                            ao_floor = _e2092.y;
                        }
                    }
                }
            }
        }
    }
    let _e2096 = flags;
    let _e2100 = flags;
    if (((_e2096 & kFlagAoMap) != 0u) && ((_e2100 & kFlagBillboard) == 0u)) {
        {
            let _e2105 = ao_floor;
            let _e2107 = ao_floor;
            let _e2109 = v_uv2_1;
            let _e2110 = textureSample(ao_map_tex, ao_map_smp, _e2109);
            ao = (_e2105 + ((1f - _e2107) * _e2110.y));
        }
    }
    let _e2114 = n_14;
    let _e2115 = sun_8;
    ndl = max(dot(_e2114, _e2115), 0f);
    let _e2122 = flags;
    is_bb_shadow = ((_e2122 & kFlagBillboard) != 0u);
    let _e2127 = flags;
    let _e2131 = flags;
    is_flag_cloth = (((_e2127 & kFlagAnimFlag) != 0u) && ((_e2131 & kFlagGrass) == 0u));
    let _e2137 = is_bb_shadow;
    let _e2138 = flags;
    is_fol_soft = (_e2137 || ((_e2138 & kFlagAnimFlag) != 0u));
    let _e2146 = frame;
    if ((kMobileFast && !(kThreeCascades)) && (_e2146.shadow.w <= 1.5f)) {
        local_48 = 240f;
    } else {
        local_48 = 420f;
    }
    let _e2155 = local_48;
    sh_dist_lim = _e2155;
    let _e2157 = shadow_scale;
    let _e2160 = is_bb_shadow;
    let _e2161 = ndl;
    let _e2168 = eye_dist;
    let _e2169 = sh_dist_lim;
    if (((_e2157 > 0.001f) && (_e2160 || (_e2161 > 0f))) && ((!(kMobileFast) || kThreeCascades) || (_e2168 < _e2169))) {
        {
            let _e2173 = is_flag_cloth;
            if _e2173 {
                let _e2174 = v_position_1;
                let _e2175 = up_10;
                let _e2179 = sun_8;
                local_49 = ((_e2174 + (_e2175 * 0.35f)) + (_e2179 * 0.25f));
            } else {
                let _e2183 = v_position_1;
                local_49 = _e2183;
            }
            let _e2185 = local_49;
            sh_pos = _e2185;
            let _e2187 = sh_pos;
            let _e2188 = is_bb_shadow;
            let _e2189 = is_flag_cloth;
            if (_e2188 || _e2189) {
                let _e2191 = up_10;
                local_50 = _e2191;
            } else {
                let _e2192 = n_geom;
                local_50 = _e2192;
            }
            let _e2194 = local_50;
            let _e2195 = is_bb_shadow;
            let _e2197 = is_flag_cloth;
            let _e2200 = blend_1;
            let _e2205 = blend_1;
            let _e2208 = is_bb_shadow;
            let _e2210 = is_flag_cloth;
            let _e2212 = eye_dist;
            let _e2217 = sun_shadow(_e2187, _e2194, ((!(_e2195) && !(_e2197)) && (_e2200 != kCoverage)), (((((kWorldPassMode == 2i) || (_e2205 == kCoverage)) || _e2208) || _e2210) || (kMobileFast && (_e2212 > 24f))));
            s_val = _e2217;
            let _e2219 = is_flag_cloth;
            if _e2219 {
                let _e2222 = s_val;
                local_52 = mix(0.62f, 1f, _e2222);
            } else {
                let _e2224 = is_fol_soft;
                if _e2224 {
                    let _e2227 = s_val;
                    local_51 = mix(0.38f, 1f, _e2227);
                } else {
                    let _e2229 = s_val;
                    local_51 = _e2229;
                }
                let _e2231 = local_51;
                local_52 = _e2231;
            }
            let _e2233 = local_52;
            raw_shade = _e2233;
        }
    }
    let _e2235 = raw_shade;
    let _e2236 = shadow_scale;
    shade = mix(1f, _e2235, _e2236);
    let _e2239 = frame;
    if (_e2239.sun_color.w >= 0f) {
        let _e2244 = frame;
        local_53 = max(_e2244.car_light_top.w, 0.01f);
    } else {
        local_53 = 1f;
    }
    let _e2251 = local_53;
    ibl_amb = _e2251;
    let _e2253 = flags;
    let _e2262 = flags;
    is_prop_pix = (((_e2253 & 896u) != 0u) && ((_e2262 & kFlagBillboard) == 0u));
    let _e2268 = is_fol_soft;
    let _e2269 = flags;
    let _e2274 = is_flag_cloth;
    is_veg_pix = ((_e2268 || ((_e2269 & kFlagGrass) != 0u)) && !(_e2274));
    let _e2278 = frame;
    if (_e2278.ground_color.w >= -0.5f) {
        local_54 = 1f;
    } else {
        local_54 = 0f;
    }
    let _e2287 = local_54;
    let _e2291 = up_10;
    let _e2292 = sun_8;
    let _e2297 = frame;
    day_bounce = ((_e2287 * smoothstep(-0.02f, 0.18f, dot(_e2291, _e2292))) * (1f - clamp(_e2297.sky_color.w, 0f, 1f)));
    let _e2306 = is_veg_pix;
    if _e2306 {
        local_56 = 1.38f;
    } else {
        let _e2308 = is_prop_pix;
        if _e2308 {
            local_55 = 1.28f;
        } else {
            local_55 = 1.22f;
        }
        let _e2312 = local_55;
        local_56 = _e2312;
    }
    let _e2314 = local_56;
    amb_day_gain = _e2314;
    let _e2316 = is_prop_pix;
    let _e2317 = is_veg_pix;
    if (_e2316 || _e2317) {
        let _e2320 = sky_col;
        let _e2323 = gnd_col;
        local_57 = ((0.72f * _e2320) + (0.28f * _e2323));
    } else {
        let _e2326 = gnd_col;
        let _e2327 = sky_col;
        let _e2330 = n_14;
        let _e2331 = up_10;
        local_57 = mix(_e2326, _e2327, vec3((0.5f + (0.5f * dot(_e2330, _e2331)))));
    }
    let _e2338 = local_57;
    let _e2340 = amb_day_gain;
    let _e2341 = day_bounce;
    hemi_amb = (_e2338 * mix(1f, _e2340, _e2341));
    let _e2345 = draw;
    let _e2348 = draw;
    emissive_force = clamp(((_e2345.params.z - floor((_e2348.params.z + 0.01f))) / 0.45f), 0f, 1f);
    let _e2361 = flags;
    has_lm = ((_e2361 & kFlagLightMap) != 0u);
    let _e2366 = flags;
    has_em = ((_e2366 & kFlagEmissiveMap) != 0u);
    let _e2374 = has_lm;
    if _e2374 {
        {
            let _e2375 = frame;
            let _e2378 = emissive_force;
            lm_gain = max(_e2375.sky_color.w, _e2378);
            let _e2381 = lm_gain;
            if (_e2381 > 0.002f) {
                {
                    let _e2384 = v_uv2_1;
                    let _e2385 = sample_light_map_clamp(_e2384);
                    let _e2387 = lm_gain;
                    let _e2388 = lm_scale;
                    lm_irrad = (_e2385.xyz * (_e2387 * _e2388));
                }
            }
        }
    }
    let _e2391 = blend_1;
    let _e2393 = flags;
    let _e2403 = flags;
    is_terrain_or_road = (((_e2391 == kOpaque) && ((_e2393 & 1048588u) != 0u)) && ((_e2403 & 229424u) == 0u));
    let _e2418 = is_terrain_or_road;
    let _e2419 = v_colour_1;
    if (_e2418 && (_e2419.w < 0.995f)) {
        let _e2424 = v_colour_1;
        let _e2426 = v_colour_1;
        local_58 = (_e2424.w * _e2426.w);
    } else {
        local_58 = 1f;
    }
    let _e2431 = local_58;
    vcol_a_dark = _e2431;
    let _e2433 = t_1;
    let _e2435 = vcol_a_dark;
    albedo_shaded = (_e2433.xyz * _e2435);
    let _e2438 = is_prop_pix;
    let _e2440 = is_fol_soft;
    let _e2443 = shadow_scale;
    if ((!(_e2438) && !(_e2440)) && (_e2443 > 0.001f)) {
        let _e2448 = shade;
        let _e2450 = shadow_scale;
        let _e2452 = shadow_ambient_tint(((1f - _e2448) * _e2450));
        local_59 = _e2452;
    } else {
        local_59 = vec3(1f);
    }
    let _e2456 = local_59;
    sh_amb_mod = _e2456;
    let _e2458 = is_veg_pix;
    if _e2458 {
        let _e2459 = ndl;
        let _e2460 = n_14;
        let _e2461 = sun_8;
        local_60 = mix(_e2459, clamp(((dot(_e2460, _e2461) * 0.55f) + 0.45f), 0f, 1f), 0.65f);
    } else {
        let _e2472 = ndl;
        local_60 = _e2472;
    }
    let _e2474 = local_60;
    ndl_eff = _e2474;
    let _e2476 = sun_col;
    let _e2479 = day_bounce;
    let _e2482 = ndl_eff;
    let _e2484 = shade;
    let _e2486 = hemi_amb;
    let _e2487 = sh_amb_mod;
    let _e2490 = ao;
    let _e2492 = lm_irrad;
    light = ((((((_e2476 * mix(1f, 1.18f, _e2479)) * _e2482) * _e2484) + (_e2486 * _e2487)) * _e2490) + _e2492);
    let _e2495 = albedo_shaded;
    let _e2496 = light;
    let _e2498 = draw;
    colour_4 = ((_e2495 * _e2496) * _e2498.up.w);
    let _e2511 = flags;
    let _e2516 = flags;
    is_road_pix = (((kWorldPassMode != 2i) && ((_e2511 & kFlagRoad) != 0u)) && ((_e2516 & kFlagBillboard) == 0u));
    let _e2522 = is_road_pix;
    if _e2522 {
        {
            let _e2524 = t_1;
            inv_b = (1f / max(_e2524.z, 0.02f));
            let _e2530 = t_1;
            let _e2532 = inv_b;
            rb_ratio = (_e2530.x * _e2532);
            let _e2535 = t_1;
            let _e2537 = inv_b;
            gb_ratio = (_e2535.y * _e2537);
            let _e2540 = t_1;
            let _e2542 = t_1;
            rg_ratio = (_e2540.x / max(_e2542.y, 0.02f));
            let _e2550 = rb_ratio;
            let _e2554 = gb_ratio;
            let _e2560 = rg_ratio;
            ochre_mask = ((smoothstep(1.3f, 1.85f, _e2550) * smoothstep(1.1f, 1.42f, _e2554)) * (1f - smoothstep(1.75f, 2.35f, _e2560)));
            let _e2565 = has_real_spec;
            if _e2565 {
                let _e2566 = ochre_mask;
                local_61 = (_e2566 * 0.78f);
            } else {
                let _e2569 = ochre_mask;
                local_61 = _e2569;
            }
            let _e2571 = local_61;
            dirt_road = _e2571;
            let _e2575 = dirt_road;
            road_asphalt_w = (1f - (0.86f * _e2575));
            let _e2581 = layer_b_w;
            let _e2585 = layer_c_w;
            let _e2588 = road_asphalt_w;
            road_layer_spec = ((mix(1f, 0.4f, _e2581) * mix(1f, 0.26f, _e2585)) * _e2588);
            let _e2592 = layer_b_w;
            let _e2596 = layer_c_w;
            let _e2601 = dirt_road;
            road_layer_gloss = ((mix(1f, 0.34f, _e2592) * mix(1f, 0.22f, _e2596)) * mix(1f, 0.25f, _e2601));
            if kEnableSsr {
                let _e2606 = spec_mask;
                let _e2609 = road_spec_mod;
                let _e2611 = road_layer_spec;
                surf_gloss = clamp((((0.18f + (0.24f * _e2606)) * _e2609) * _e2611), 0.02f, 0.44f);
            }
            let _e2619 = up_10;
            let _e2620 = sun_8;
            let _e2624 = frame;
            road_day = (smoothstep(-0.04f, 0.16f, dot(_e2619, _e2620)) * (1f - clamp(_e2624.sky_color.w, 0f, 1f)));
            let _e2633 = road_day;
            if (_e2633 > 0.001f) {
                {
                    let _e2636 = n_14;
                    let _e2637 = view;
                    nv_road = clamp(dot(_e2636, _e2637), 0f, 1f);
                    let _e2643 = view;
                    let _e2645 = n_14;
                    road_refl_dir = reflect(-(_e2643), _e2645);
                    let _e2648 = road_refl_dir;
                    let _e2649 = sun_8;
                    rs_dot = max(dot(_e2648, _e2649), 0f);
                    let _e2654 = rs_dot;
                    let _e2655 = rs_dot;
                    rs2_ = (_e2654 * _e2655);
                    if kMobileFast {
                        let _e2658 = rs2_;
                        let _e2659 = rs2_;
                        local_62 = (_e2658 * _e2659);
                    } else {
                        let _e2661 = rs_dot;
                        local_62 = pow(_e2661, 4.5f);
                    }
                    let _e2665 = local_62;
                    road_sun_align = _e2665;
                    let _e2667 = gnd_col;
                    let _e2668 = sky_col;
                    let _e2672 = ibl_amb;
                    let _e2676 = frame;
                    let _e2682 = frame;
                    let _e2687 = sun_col;
                    let _e2691 = road_sun_align;
                    road_env_col = mix((((mix(_e2667, _e2668, vec3(0.58f)) * _e2672) * 1.05f) + (_e2676.fog_color.xyz * 0.2f)), max((_e2682.fog_scatter.xyz * 1.35f), (_e2687 * 0.85f)), vec3(_e2691));
                    let _e2696 = nv_road;
                    omv_rd = (1f - _e2696);
                    let _e2699 = omv_rd;
                    let _e2700 = omv_rd;
                    omv_rd2_ = (_e2699 * _e2700);
                    let _e2705 = omv_rd2_;
                    let _e2706 = omv_rd2_;
                    let _e2710 = road_layer_spec;
                    let _e2712 = road_spec_mod;
                    let _e2716 = shade;
                    let _e2719 = ao;
                    let _e2721 = road_day;
                    road_env_fres = ((((((0.02f + (0.13f * (_e2705 * _e2706))) * _e2710) * _e2712) * mix(0.2f, 1f, _e2716)) * _e2719) * _e2721);
                    let _e2724 = colour_4;
                    let _e2725 = road_env_col;
                    let _e2726 = road_env_fres;
                    let _e2728 = draw;
                    colour_4 = (_e2724 + ((_e2725 * _e2726) * _e2728.up.w));
                }
            }
        }
    }
    let _e2737 = refl_strength;
    let _e2741 = flags;
    if (((kWorldPassMode != 2i) && (_e2737 > 0.01f)) && ((_e2741 & kFlagBillboard) == 0u)) {
        {
            let _e2748 = spec_mask;
            refl_mask = mix(0.75f, 1f, sqrt(clamp(_e2748, 0f, 1f)));
            let _e2754 = is_road_pix;
            if (kEnableSsr && !(_e2754)) {
                let _e2759 = refl_mask;
                surf_gloss = clamp((0.32f + (0.36f * _e2759)), 0.3f, 0.68f);
            }
            let _e2765 = n_14;
            let _e2766 = view;
            nv_r = clamp(dot(_e2765, _e2766), 0f, 1f);
            let _e2772 = view;
            let _e2774 = n_14;
            r_dir = reflect(-(_e2772), _e2774);
            let _e2777 = r_dir;
            let _e2778 = up_10;
            r_up = dot(_e2777, _e2778);
            let _e2781 = r_up;
            if (_e2781 < 0.04f) {
                let _e2784 = r_dir;
                let _e2785 = up_10;
                let _e2787 = r_up;
                r_dir = normalize((_e2784 + (_e2785 * (0.04f - _e2787))));
            }
            let _e2794 = refl_strength;
            let _e2801 = geom_spec_var;
            refl_mip = clamp((mix(2.5f, 1.2f, clamp((_e2794 * 0.45f), 0f, 1f)) + (f32(_e2801) * 8f)), 0f, 5f);
            let _e2810 = frame;
            let _e2816 = eye_dist;
            if ((_e2810.shadow_far_bias.z > 0.5f) && (!(kMobileFast) || (_e2816 < 120f))) {
                let _e2821 = r_dir;
                let _e2822 = render_to_game_dir(_e2821);
                let _e2823 = refl_mip;
                let _e2824 = textureSampleLevel(environment_tex, environment_smp, _e2822, _e2823);
                let _e2827 = sanitize_hdr(_e2824.xyz, 32f);
                local_63 = _e2827;
            } else {
                let _e2828 = gnd_col;
                let _e2829 = sky_col;
                let _e2833 = r_dir;
                let _e2834 = up_10;
                let _e2839 = ibl_amb;
                local_63 = (mix(_e2828, _e2829, vec3(smoothstep(-0.08f, 0.35f, dot(_e2833, _e2834)))) * _e2839);
            }
            let _e2842 = local_63;
            env_refl = _e2842;
            let _e2844 = n_14;
            let _e2845 = up_10;
            up_fac = clamp(((dot(_e2844, _e2845) * 0.5f) + 0.5f), 0f, 1f);
            let _e2855 = gnd_col;
            let _e2856 = sky_col;
            let _e2859 = up_fac;
            let _e2864 = ibl_amb;
            bounce_floor = ((mix(_e2855, _e2856, vec3((0.25f + (0.55f * _e2859)))) * _e2864) * 0.72f);
            let _e2869 = env_refl;
            let _e2870 = bounce_floor;
            env_refl = max(_e2869, _e2870);
            let _e2873 = nv_r;
            omv_r = (1f - _e2873);
            let _e2878 = omv_r;
            let _e2879 = omv_r;
            let _e2881 = omv_r;
            let _e2885 = refl_mask;
            let _e2887 = refl_strength;
            fres_refl = (((0.15f + (0.65f * ((_e2878 * _e2879) * _e2881))) * _e2885) * clamp((_e2887 * 0.42f), 0.18f, 0.88f));
            let _e2895 = hemi_amb;
            let _e2898 = up_fac;
            let _e2902 = refl_mask;
            satin_sheen = ((_e2895 * (0.07f + (0.08f * _e2898))) * _e2902);
            let _e2905 = colour_4;
            let _e2906 = env_refl;
            let _e2907 = fres_refl;
            let _e2911 = shade;
            let _e2914 = satin_sheen;
            let _e2916 = ao;
            let _e2918 = draw;
            colour_4 = (_e2905 + (((((_e2906 * _e2907) * mix(0.62f, 1f, _e2911)) + _e2914) * _e2916) * _e2918.up.w));
        }
    }
    let _e2923 = ndl;
    let _e2926 = flags;
    if ((_e2923 > 0f) && ((_e2926 & kFlagBillboard) == 0u)) {
        {
            let _e2931 = n_14;
            n_hp = _e2931;
            let _e2933 = view;
            v_hp = _e2933;
            let _e2935 = sun_8;
            s_hp = _e2935;
            let _e2937 = v_hp;
            let _e2938 = s_hp;
            let _e2939 = safe_half_vec(_e2937, _e2938);
            h_v = _e2939;
            let _e2941 = n_hp;
            let _e2942 = v_hp;
            nv_s = clamp(dot(_e2941, _e2942), 0f, 1f);
            let _e2949 = nv_s;
            omv_s = (1f - _e2949);
            let _e2952 = omv_s;
            let _e2953 = omv_s;
            omv_s2_ = (_e2952 * _e2953);
            let _e2956 = is_road_pix;
            if _e2956 {
                {
                    let _e2957 = frame;
                    if (_e2957.track_road_rotor.x > 0.01f) {
                        let _e2962 = frame;
                        local_64 = _e2962.track_road_rotor.x;
                    } else {
                        local_64 = 0.6f;
                    }
                    let _e2967 = local_64;
                    road_spec_scale = _e2967;
                    let _e2969 = frame;
                    if (_e2969.track_road_rotor.y >= 4f) {
                        let _e2974 = frame;
                        local_65 = _e2974.track_road_rotor.y;
                    } else {
                        local_65 = 24f;
                    }
                    let _e2979 = local_65;
                    road_gloss = _e2979;
                    let _e2981 = flags;
                    if ((_e2981 & 16400u) == 0u) {
                        {
                            let _e2988 = draw;
                            rp = unpack2x16float(bitcast<u32>(_e2988.params.w));
                            let _e2994 = rp;
                            let _e2998 = rp;
                            let _e3003 = rp;
                            let _e3008 = rp;
                            if ((((_e2994.x > 0.01f) && (_e2998.x <= 4f)) && (_e3003.y >= 4f)) && (_e3008.y <= 256f)) {
                                {
                                    let _e3013 = rp;
                                    road_spec_scale = _e3013.x;
                                    let _e3015 = rp;
                                    road_gloss = _e3015.y;
                                }
                            }
                        }
                    }
                    let _e3017 = road_spec_scale;
                    let _e3018 = frame;
                    road_spec_scale = (_e3017 * clamp(_e3018.track_road_rotor.z, 0.1f, 3f));
                    if kMobileFast {
                        local_66 = 48f;
                    } else {
                        local_66 = 96f;
                    }
                    let _e3028 = local_66;
                    let _e3030 = eye_dist;
                    aa_gloss_cap = mix(_e3028, 18f, clamp((_e3030 / 90f), 0f, 1f));
                    let _e3038 = road_gloss;
                    let _e3039 = road_layer_gloss;
                    let _e3043 = aa_gloss_cap;
                    eff_gloss_raw = min(max((_e3038 * _e3039), 6f), _e3043);
                    let _e3046 = eff_gloss_raw;
                    let _e3047 = geom_spec_var;
                    let _e3048 = spec_aa_power(_e3046, _e3047);
                    eff_gloss = _e3048;
                    let _e3050 = eff_gloss;
                    let _e3053 = eff_gloss_raw;
                    road_aa_e = clamp(((_e3050 + 2f) / (_e3053 + 2f)), 0.35f, 1f);
                    if kMobileFast {
                        let _e3063 = omv_s2_;
                        let _e3064 = omv_s2_;
                        local_67 = (_e3063 * _e3064);
                    } else {
                        let _e3066 = omv_s;
                        local_67 = pow(_e3066, 3.5f);
                    }
                    let _e3070 = local_67;
                    fres_r = (0.05f + (0.42f * _e3070));
                    let _e3074 = n_hp;
                    let _e3075 = h_v;
                    nh_r = clamp(dot(_e3074, _e3075), 0f, 1f);
                    let _e3081 = nh_r;
                    let _e3082 = nh_r;
                    nh_r2_ = (_e3081 * _e3082);
                    let _e3087 = ndl;
                    let _e3091 = ndl;
                    road_sun_vis = (smoothstep(0f, 0.14f, _e3087) * mix(0.55f, 1f, _e3091));
                    if kMobileFast {
                        let _e3095 = nh_r2_;
                        let _e3096 = nh_r2_;
                        local_68 = (_e3095 * _e3096);
                    } else {
                        let _e3098 = nh_r;
                        let _e3099 = eff_gloss;
                        let _e3104 = safe_spec_pow(_e3098, max((_e3099 * 0.18f), 3.5f));
                        local_68 = _e3104;
                    }
                    let _e3106 = local_68;
                    broad_spec = _e3106;
                    let _e3108 = nh_r;
                    let _e3109 = eff_gloss;
                    let _e3110 = safe_spec_pow(_e3108, _e3109);
                    let _e3112 = road_aa_e;
                    let _e3115 = broad_spec;
                    let _e3119 = road_spec_scale;
                    let _e3123 = road_layer_spec;
                    let _e3125 = fres_r;
                    let _e3127 = spec_mask;
                    let _e3129 = road_spec_mod;
                    let _e3131 = road_sun_vis;
                    let _e3133 = shade;
                    spec_r = (((((((((_e3110 * (0.68f * _e3112)) + (_e3115 * 0.26f)) * (_e3119 / 0.72f)) * _e3123) * _e3125) * _e3127) * _e3129) * _e3131) * _e3133);
                    let _e3136 = spec_r;
                    if kMobileFast {
                        local_69 = 1.15f;
                    } else {
                        local_69 = 2.2f;
                    }
                    let _e3140 = local_69;
                    spec_r = min(_e3136, _e3140);
                    let _e3142 = colour_4;
                    let _e3143 = sun_col;
                    let _e3144 = spec_r;
                    let _e3147 = draw;
                    colour_4 = (_e3142 + ((_e3143 * f32(_e3144)) * _e3147.up.w));
                }
            } else {
                let _e3154 = refl_strength;
                if ((kWorldPassMode != 2i) && (_e3154 > 0.01f)) {
                    {
                        let _e3158 = n_hp;
                        let _e3159 = h_v;
                        nh_g = clamp(dot(_e3158, _e3159), 0f, 1f);
                        let _e3167 = omv_s2_;
                        let _e3168 = omv_s;
                        fres_g = (0.14f + (0.48f * (_e3167 * _e3168)));
                        let _e3174 = geom_spec_var;
                        let _e3175 = spec_aa_power(36f, _e3174);
                        p36_aa = _e3175;
                        let _e3177 = p36_aa;
                        p36_e = clamp(((_e3177 + 2f) / 38f), 0.35f, 1f);
                        let _e3186 = nh_g;
                        let _e3188 = safe_spec_pow(_e3186, 6.5f);
                        let _e3191 = nh_g;
                        let _e3192 = p36_aa;
                        let _e3193 = safe_spec_pow(_e3191, _e3192);
                        let _e3195 = p36_e;
                        let _e3199 = fres_g;
                        let _e3201 = refl_mask;
                        let _e3203 = ndl;
                        let _e3205 = shade;
                        spec_g = ((((((_e3188 * 0.42f) + (_e3193 * (0.48f * _e3195))) * _e3199) * _e3201) * _e3203) * _e3205);
                        let _e3208 = colour_4;
                        let _e3209 = sun_col;
                        let _e3210 = spec_g;
                        let _e3213 = draw;
                        colour_4 = (_e3208 + ((_e3209 * f32(_e3210)) * _e3213.up.w));
                    }
                } else {
                    let _e3218 = has_real_spec;
                    if _e3218 {
                        {
                            let _e3220 = t_1;
                            inv_bt = (1f / max(_e3220.z, 0.02f));
                            let _e3228 = t_1;
                            let _e3230 = inv_bt;
                            let _e3235 = t_1;
                            let _e3237 = inv_bt;
                            let _e3244 = t_1;
                            let _e3246 = t_1;
                            ochre_t = ((smoothstep(1.3f, 1.85f, (_e3228.x * _e3230)) * smoothstep(1.1f, 1.42f, (_e3235.y * _e3237))) * (1f - smoothstep(1.75f, 2.35f, (_e3244.x / max(_e3246.y, 0.02f)))));
                            let _e3257 = ochre_t;
                            matte_soil = mix(1f, 0.52f, _e3257);
                            let _e3262 = layer_b_w;
                            let _e3266 = layer_c_w;
                            let _e3269 = matte_soil;
                            terrain_layer_spec = ((mix(1f, 0.5f, _e3262) * mix(1f, 0.36f, _e3266)) * _e3269);
                            let _e3274 = layer_b_w;
                            let _e3277 = layer_c_w;
                            let _e3287 = ochre_t;
                            terrain_layer_gloss = (mix(14f, 8f, clamp(((_e3274 * 0.72f) + (_e3277 * 0.88f)), 0f, 1f)) * mix(1f, 0.45f, _e3287));
                            let _e3291 = terrain_layer_gloss;
                            let _e3292 = geom_spec_var;
                            let _e3293 = spec_aa_power(_e3291, _e3292);
                            terrain_gloss_aa = _e3293;
                            if kEnableSsr {
                                let _e3297 = spec_mask;
                                let _e3300 = terrain_layer_spec;
                                surf_gloss = clamp(((0.05f + (0.08f * _e3297)) * _e3300), 0f, 0.13f);
                            }
                            let _e3307 = omv_s2_;
                            let _e3308 = omv_s2_;
                            fres = (0.03f + (0.12f * (_e3307 * _e3308)));
                            let _e3313 = n_hp;
                            let _e3314 = h_v;
                            let _e3316 = terrain_gloss_aa;
                            let _e3317 = safe_spec_pow(dot(_e3313, _e3314), _e3316);
                            let _e3318 = fres;
                            let _e3320 = spec_mask;
                            let _e3322 = terrain_layer_spec;
                            let _e3324 = ndl;
                            let _e3326 = shade;
                            spec = ((((((_e3317 * _e3318) * _e3320) * _e3322) * _e3324) * _e3326) * 0.22f);
                            let _e3331 = colour_4;
                            let _e3332 = sun_col;
                            let _e3333 = spec;
                            let _e3336 = draw;
                            colour_4 = (_e3331 + ((_e3332 * f32(_e3333)) * _e3336.up.w));
                        }
                    }
                }
            }
        }
    }
    if kMobileFast {
        if (kWorldPassMode == 2i) {
            local_70 = 2i;
        } else {
            local_70 = 4i;
        }
        let _e3346 = local_70;
        local_71 = _e3346;
    } else {
        local_71 = 24i;
    }
    let _e3349 = local_71;
    hl_cap = _e3349;
    let _e3351 = headlights;
    let _e3357 = hl_cap;
    hl_count = min(i32((_e3351.count_night.x + 0.5f)), _e3357);
    let _e3360 = headlights;
    hl_night = _e3360.count_night.y;
    if (kWorldPassMode == 2i) {
        local_72 = 42f;
    } else {
        local_72 = 75f;
    }
    let _e3369 = local_72;
    hl_max_dist = _e3369;
    let _e3374 = hl_count;
    let _e3378 = hl_night;
    if kMobileFast {
        local_73 = 0.02f;
    } else {
        local_73 = 0.004f;
    }
    let _e3382 = local_73;
    let _e3386 = eye_dist;
    let _e3387 = hl_max_dist;
    let _e3389 = flags;
    if ((((!(kEnvProbe) && !(kWorldDayOnly)) && (_e3374 > 0i)) && (_e3378 > _e3382)) && (!(kMobileFast) || ((_e3386 < _e3387) && ((_e3389 & kFlagBillboard) == 0u)))) {
        {
            loop {
                let _e3401 = i_4;
                let _e3402 = hl_count;
                if !((_e3401 < _e3402)) {
                    break;
                }
                {
                    let _e3408 = i_4;
                    let _e3411 = headlights.beams[_e3408];
                    origin = _e3411.origin_range.xyz;
                    let _e3415 = i_4;
                    let _e3418 = headlights.beams[_e3415];
                    range = _e3418.origin_range.w;
                    let _e3422 = v_position_1;
                    let _e3423 = origin;
                    to_p = (_e3422 - _e3423);
                    let _e3426 = to_p;
                    let _e3427 = to_p;
                    d2_ = dot(_e3426, _e3427);
                    let _e3430 = d2_;
                    let _e3431 = range;
                    let _e3432 = range;
                    let _e3435 = d2_;
                    if ((_e3430 >= (_e3431 * _e3432)) || (_e3435 < 0.04f)) {
                        continue;
                    }
                    let _e3439 = i_4;
                    let _e3442 = headlights.beams[_e3439];
                    bdir = _e3442.dir_power.xyz;
                    let _e3446 = to_p;
                    let _e3447 = bdir;
                    fwd_dot = dot(_e3446, _e3447);
                    let _e3450 = fwd_dot;
                    if (_e3450 <= 0.15f) {
                        continue;
                    }
                    let _e3453 = i_4;
                    let _e3456 = headlights.beams[_e3453];
                    let _e3458 = v_position_1;
                    c_13 = (_e3456.proj * vec4<f32>(_e3458.x, _e3458.y, _e3458.z, 1f));
                    let _e3466 = c_13;
                    if (_e3466.w <= 0.05f) {
                        continue;
                    }
                    let _e3470 = c_13;
                    let _e3472 = c_13;
                    buv = (((_e3470.xy / vec2(_e3472.w)) * 0.5f) + vec2(0.5f));
                    let _e3482 = buv;
                    let _e3486 = buv;
                    let _e3491 = buv;
                    let _e3496 = buv;
                    if ((((_e3482.x <= 0f) || (_e3486.x >= 1f)) || (_e3491.y <= 0f)) || (_e3496.y >= 1f)) {
                        continue;
                    }
                    let _e3501 = buv;
                    let _e3502 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e3501);
                    ck = _e3502;
                    let _e3504 = ck;
                    let _e3506 = ck;
                    let _e3509 = ck;
                    let _e3512 = ck;
                    pattern = (max(max(_e3504.x, _e3506.y), _e3509.z) * max(_e3512.w, 0.25f));
                    let _e3518 = d2_;
                    dist = sqrt(_e3518);
                    let _e3522 = dist;
                    let _e3523 = range;
                    att_u = clamp(f32((1f - (_e3522 / _e3523))), 0f, 1f);
                    if kMobileFast {
                        let _e3531 = att_u;
                        let _e3532 = att_u;
                        local_74 = (_e3531 * sqrt(_e3532));
                    } else {
                        let _e3535 = att_u;
                        local_74 = pow(_e3535, 1.42f);
                    }
                    let _e3539 = local_74;
                    att = _e3539;
                    let _e3543 = buv;
                    let _e3549 = buv;
                    let _e3556 = buv;
                    let _e3563 = buv;
                    edge = (((smoothstep(0f, 0.16f, _e3543.x) * (1f - smoothstep(0.84f, 1f, _e3549.x))) * smoothstep(0f, 0.14f, _e3556.y)) * (1f - smoothstep(0.86f, 1f, _e3563.y)));
                    let _e3569 = n_14;
                    let _e3570 = to_p;
                    let _e3572 = dist;
                    nl_hl = dot(_e3569, vec3<f32>((-(_e3570) / vec3(_e3572))));
                    let _e3581 = nl_hl;
                    let _e3585 = nl_hl;
                    facing = (smoothstep(-0.05f, 0.04f, _e3581) * mix(0.32f, 1f, clamp(_e3585, 0f, 1f)));
                    let _e3592 = hl_sum;
                    let _e3593 = i_4;
                    let _e3596 = headlights.beams[_e3593];
                    let _e3604 = pattern;
                    let _e3606 = att;
                    let _e3608 = edge;
                    let _e3610 = facing;
                    let _e3612 = i_4;
                    let _e3615 = headlights.beams[_e3612];
                    hl_sum = (_e3592 + ((((((_e3596.color.xyz * vec3<f32>(1f, 0.98f, 0.94f)) * _e3604) * _e3606) * _e3608) * _e3610) * _e3615.dir_power.w));
                }
                continuing {
                    let _e3405 = i_4;
                    i_4 = (_e3405 + 1i);
                }
            }
            let _e3620 = hl_sum;
            let _e3623 = hl_sum;
            hl_sum = (_e3620 / (vec3(1f) + (_e3623 * 0.14f)));
            let _e3628 = is_road_pix;
            if _e3628 {
                let _e3629 = hl_sum;
                let _e3631 = road_layer_spec;
                let _e3633 = road_spec_mod;
                let _e3635 = spec_mask;
                local_75 = (_e3629 * (((0.12f * _e3631) * _e3633) * max(_e3635, 0.35f)));
            } else {
                local_75 = vec3(0f);
            }
            let _e3643 = local_75;
            hl_road_spec = _e3643;
            let _e3645 = colour_4;
            let _e3646 = albedo_shaded;
            let _e3647 = hl_sum;
            let _e3649 = hl_road_spec;
            let _e3651 = hl_night;
            let _e3653 = draw;
            colour_4 = (_e3645 + ((((_e3646 * _e3647) + _e3649) * _e3651) * _e3653.up.w));
        }
    }
    if kMobileFast {
        local_76 = 2i;
    } else {
        local_76 = 6i;
    }
    let _e3661 = local_76;
    dyn_cap = _e3661;
    let _e3663 = frame;
    let _e3670 = dyn_cap;
    dyn_count = clamp(i32((_e3663.dyn_light_meta.x + 0.5f)), 0i, _e3670);
    let _e3676 = dyn_count;
    let _e3680 = flags;
    if (((!(kEnvProbe) && !(kWorldDayOnly)) && (_e3676 > 0i)) && ((_e3680 & kFlagBillboard) == 0u)) {
        {
            let _e3691 = is_road_pix;
            if _e3691 {
                local_77 = 24f;
            } else {
                local_77 = 14f;
            }
            let _e3695 = local_77;
            w_spec_pow = _e3695;
            let _e3697 = is_road_pix;
            if _e3697 {
                let _e3699 = road_layer_spec;
                let _e3701 = road_spec_mod;
                let _e3703 = spec_mask;
                local_80 = (((0.28f * _e3699) * _e3701) * _e3703);
            } else {
                let _e3705 = refl_strength;
                if (_e3705 > 0.01f) {
                    let _e3709 = refl_mask;
                    local_79 = (0.35f * _e3709);
                } else {
                    let _e3711 = has_real_spec;
                    if _e3711 {
                        let _e3713 = spec_mask;
                        local_78 = (0.12f * _e3713);
                    } else {
                        local_78 = 0f;
                    }
                    let _e3717 = local_78;
                    local_79 = _e3717;
                }
                let _e3719 = local_79;
                local_80 = _e3719;
            }
            let _e3721 = local_80;
            w_spec_gain = _e3721;
            let _e3723 = frame;
            if (_e3723.ground_color.w >= -0.5f) {
                local_81 = 1f;
            } else {
                local_81 = 0f;
            }
            let _e3732 = local_81;
            let _e3735 = up_10;
            let _e3736 = sun_8;
            let _e3741 = frame;
            day_sun_w = ((_e3732 * smoothstep(0.06f, 0.3f, dot(_e3735, _e3736))) * (1f - clamp(_e3741.sky_color.w, 0f, 1f)));
            loop {
                let _e3752 = i_5;
                let _e3753 = dyn_count;
                if !((_e3752 < _e3753)) {
                    break;
                }
                {
                    let _e3759 = i_5;
                    let _e3762 = frame.dyn_light_pos[_e3759];
                    lpos = _e3762.xyz;
                    let _e3765 = i_5;
                    let _e3768 = frame.dyn_light_pos[_e3765];
                    radius = max(_e3768.w, 0.5f);
                    let _e3773 = lpos;
                    let _e3774 = v_position_1;
                    to_l = (_e3773 - _e3774);
                    let _e3777 = to_l;
                    let _e3778 = to_l;
                    d2_1 = dot(_e3777, _e3778);
                    let _e3781 = radius;
                    let _e3782 = radius;
                    r2_1 = (_e3781 * _e3782);
                    let _e3785 = d2_1;
                    let _e3786 = r2_1;
                    let _e3788 = d2_1;
                    if ((_e3785 >= _e3786) || (_e3788 < 0.0001f)) {
                        continue;
                    }
                    let _e3792 = d2_1;
                    dist_1 = sqrt(_e3792);
                    let _e3795 = to_l;
                    let _e3796 = dist_1;
                    L = vec3<f32>((_e3795 / vec3(_e3796)));
                    let _e3801 = n_14;
                    let _e3802 = L;
                    ndl_l = max(dot(_e3801, _e3802), 0f);
                    let _e3807 = ndl_l;
                    if (_e3807 <= 0.001f) {
                        continue;
                    }
                    let _e3810 = d2_1;
                    let _e3811 = r2_1;
                    ratio = f32((_e3810 / _e3811));
                    let _e3816 = ratio;
                    let _e3817 = ratio;
                    win = clamp((1f - (_e3816 * _e3817)), 0f, 1f);
                    let _e3824 = win;
                    let _e3825 = win;
                    let _e3829 = d2_1;
                    att_1 = ((_e3824 * _e3825) / f32((1f + (0.28f * _e3829))));
                    let _e3835 = i_5;
                    let _e3838 = frame.dyn_light_col[_e3835];
                    raw_lc = _e3838.xyz;
                    let _e3841 = raw_lc;
                    let _e3843 = raw_lc;
                    let _e3848 = raw_lc;
                    let _e3850 = raw_lc;
                    is_red_brake = ((_e3841.x > (_e3843.y * 4.5f)) && (_e3848.x > (_e3850.z * 6f)));
                    let _e3857 = is_red_brake;
                    if _e3857 {
                        let _e3860 = day_sun_w;
                        local_82 = mix(1f, 0.05f, _e3860);
                    } else {
                        let _e3864 = day_sun_w;
                        local_82 = mix(1f, 0.65f, _e3864);
                    }
                    let _e3867 = local_82;
                    dyn_day_atten = _e3867;
                    let _e3869 = raw_lc;
                    let _e3870 = att_1;
                    let _e3871 = dyn_day_atten;
                    lcol = (_e3869 * (_e3870 * _e3871));
                    let _e3875 = dyn_diff;
                    let _e3876 = lcol;
                    let _e3877 = ndl_l;
                    dyn_diff = (_e3875 + (_e3876 * _e3877));
                    let _e3881 = w_spec_gain;
                    if (!(kMobileFast) && (_e3881 > 0.005f)) {
                        {
                            let _e3885 = L;
                            let _e3886 = view;
                            let _e3887 = safe_half_vec(_e3885, _e3886);
                            H_l = _e3887;
                            let _e3889 = n_14;
                            let _e3890 = H_l;
                            nh_l = clamp(dot(_e3889, _e3890), 0f, 1f);
                            let _e3896 = i_5;
                            let _e3899 = frame.dyn_light_col[_e3896];
                            spec_s = max(_e3899.w, 0f);
                            let _e3904 = dyn_spec;
                            let _e3905 = lcol;
                            let _e3906 = nh_l;
                            let _e3907 = w_spec_pow;
                            let _e3908 = safe_spec_pow(_e3906, _e3907);
                            let _e3911 = w_spec_gain;
                            let _e3912 = ndl_l;
                            let _e3914 = spec_s;
                            dyn_spec = (_e3904 + ((_e3905 * f32(_e3908)) * ((_e3911 * _e3912) * _e3914)));
                        }
                    }
                }
                continuing {
                    let _e3756 = i_5;
                    i_5 = (_e3756 + 1i);
                }
            }
            let _e3918 = colour_4;
            let _e3919 = albedo_shaded;
            let _e3920 = dyn_diff;
            let _e3922 = dyn_spec;
            let _e3924 = ao;
            let _e3926 = draw;
            colour_4 = (_e3918 + ((((_e3919 * _e3920) + _e3922) * _e3924) * _e3926.up.w));
        }
    }
    let _e3931 = has_em;
    if _e3931 {
        {
            let _e3932 = v_emissive_thresh_1;
            let _e3935 = v_emissive_thresh_1;
            let _e3938 = frame;
            lit_flag = smoothstep((_e3932 - 0.04f), (_e3935 + 0.04f), _e3938.sky_color.w);
            let _e3943 = lit_flag;
            let _e3944 = emissive_force;
            em_gain = max(_e3943, _e3944);
            let _e3947 = em_gain;
            if (_e3947 > 0.002f) {
                {
                    let _e3950 = v_uv0_1;
                    let _e3951 = draw;
                    em_uv = (_e3950 * _e3951.tint.xy);
                    let _e3956 = has_lm;
                    if _e3956 {
                        let _e3957 = em_uv;
                        let _e3958 = textureSample(layer_c_tex, layer_c_smp, _e3957);
                        local_83 = _e3958.xyz;
                    } else {
                        let _e3960 = em_uv;
                        let _e3961 = textureSample(light_map_tex, light_map_smp, _e3960);
                        local_83 = _e3961.xyz;
                    }
                    let _e3964 = local_83;
                    em = _e3964;
                    let _e3966 = colour_4;
                    let _e3967 = em;
                    let _e3968 = em_gain;
                    let _e3971 = frame;
                    let _e3976 = draw;
                    colour_4 = (_e3966 + (((_e3967 * _e3968) * (1.6f * _e3971.mat_water_shallow.w)) * _e3976.up.w));
                }
            }
        }
    }
    let _e3985 = frame;
    let _e3992 = has_lm;
    let _e3993 = has_em;
    if (((!(kWorldDayOnly) && (kWorldPassMode != 2i)) && (_e3985.ground_color.w < -0.5f)) && (_e3992 || _e3993)) {
        {
            let _e3996 = draw;
            ip = unpack2x16float(bitcast<u32>(_e3996.params.w));
            let _e4002 = frame;
            amb = _e4002.ambient_color.xyz;
            let _e4006 = has_lm;
            if _e4006 {
                {
                    let _e4007 = flags;
                    if ((_e4007 & kFlagAoMap) != 0u) {
                        let _e4011 = v_uv2_1;
                        let _e4012 = textureSample(ao_map_tex, ao_map_smp, _e4011);
                        local_84 = _e4012.y;
                    } else {
                        local_84 = 1f;
                    }
                    let _e4016 = local_84;
                    ao_i = _e4016;
                    let _e4018 = t_1;
                    let _e4020 = ip;
                    let _e4023 = v_uv2_1;
                    let _e4024 = sample_light_map_clamp(_e4023);
                    let _e4026 = ao_i;
                    let _e4029 = amb;
                    colour_4 = ((_e4018.xyz * _e4020.x) * (_e4024.xyz + ((_e4026 + 0.05f) * _e4029)));
                    let _e4033 = has_em;
                    if _e4033 {
                        let _e4034 = colour_4;
                        let _e4035 = v_uv0_1;
                        let _e4036 = draw;
                        let _e4040 = textureSample(layer_c_tex, layer_c_smp, (_e4035 * _e4036.tint.xy));
                        let _e4042 = ip;
                        colour_4 = (_e4034 + (_e4040.xyz * _e4042.x));
                    }
                }
            } else {
                {
                    let _e4046 = t_1;
                    let _e4048 = ip;
                    let _e4051 = amb;
                    let _e4053 = v_uv0_1;
                    let _e4054 = draw;
                    let _e4058 = textureSample(light_map_tex, light_map_smp, (_e4053 * _e4054.tint.xy));
                    let _e4060 = ip;
                    colour_4 = (((_e4046.xyz * _e4048.x) * _e4051) + (_e4058.xyz * _e4060.x));
                }
            }
            let _e4064 = colour_4;
            let _e4065 = draw;
            colour_4 = (_e4064 * _e4065.up.w);
        }
    }
    let _e4069 = frame;
    let _e4074 = blend_1;
    let _e4077 = flags;
    let _e4083 = draw;
    if ((((_e4069.track_crowd_light.w > 0.5f) && (_e4074 == kOpaque)) && (_e4077 == 2049u)) && (abs((_e4083.params.w - 1f)) < 0.001f)) {
        {
            let _e4094 = n_14;
            let _e4095 = up_10;
            crowd_u = clamp((0.5f + (0.5f * dot(_e4094, _e4095))), 0f, 1f);
            let _e4103 = frame;
            c_dark = clamp(_e4103.track_crowd_dark.xyz, vec3(0.2f), vec3(1.5f));
            let _e4112 = frame;
            c_light = clamp(_e4112.track_crowd_light.xyz, vec3(0.5f), vec3(2f));
            let _e4129 = crowd_u;
            c_def = mix(vec3<f32>(0.501f, 0.521f, 0.541f), vec3<f32>(1.5f, 1.5f, 1.5f), vec3(_e4129));
            let _e4133 = colour_4;
            let _e4134 = c_dark;
            let _e4135 = c_light;
            let _e4136 = crowd_u;
            let _e4139 = c_def;
            colour_4 = (_e4133 * clamp((mix(_e4134, _e4135, vec3(_e4136)) / max(_e4139, vec3(0.1f))), vec3(0.55f), vec3(1.55f)));
        }
    }
    let _e4150 = colour_4;
    let _e4151 = eye_dist;
    let _e4152 = view;
    let _e4154 = up_10;
    let _e4155 = sun_8;
    let _e4156 = apply_haze_dir(_e4150, _e4151, -(_e4152), _e4154, _e4155);
    colour_4 = _e4156;
    let _e4159 = colour_4;
    let _e4160 = out_rgb(_e4159);
    encoded = _e4160;
    let _e4162 = blend_1;
    if (_e4162 == kAlpha) {
        {
            let _e4164 = encoded;
            let _e4165 = alpha;
            let _e4166 = (_e4164 * _e4165);
            let _e4167 = alpha;
            out_color = vec4<f32>(_e4166.x, _e4166.y, _e4166.z, _e4167);
            return;
        }
    } else {
        let _e4172 = blend_1;
        if ((_e4172 == kOpaque) && kLinearOut) {
            {
                let _e4175 = encoded;
                let _e4176 = surf_gloss;
                out_color = vec4<f32>(_e4175.x, _e4175.y, _e4175.z, _e4176);
                return;
            }
        } else {
            {
                let _e4181 = encoded;
                let _e4182 = alpha;
                out_color = vec4<f32>(_e4181.x, _e4181.y, _e4181.z, _e4182);
                return;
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
