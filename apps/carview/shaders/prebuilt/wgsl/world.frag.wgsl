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

fn select_sun_cascade(p_6: vec3<f32>, n: vec3<f32>, out_sc: ptr<function, vec4<f32>>, out_layer: ptr<function, f32>, out_c_scale: ptr<function, f32>, out_fade: ptr<function, f32>, out_use_pcss: ptr<function, bool>, out_sc2_: ptr<function, vec4<f32>>, out_layer2_: ptr<function, f32>, out_blend: ptr<function, f32>) -> bool {
    var p_7: vec3<f32>;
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

    p_7 = p_6;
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
    let _e259 = p_7;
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
                            let _e303 = p_7;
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
            let _e347 = p_7;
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
                            let _e392 = p_7;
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
            let _e436 = p_7;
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
                            let _e492 = p_7;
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
            let _e536 = p_7;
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

fn sun_shadow_fast_1tap(p_8: vec3<f32>, n_2: vec3<f32>) -> f32 {
    var p_9: vec3<f32>;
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

    p_9 = p_8;
    n_3 = n_2;
    let _e223 = frame;
    if (_e223.shadow.x < 0.5f) {
        return 1f;
    }
    let _e229 = n_3;
    nh_1 = vec3<f32>(_e229);
    let _e232 = frame;
    let _e234 = p_9;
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
            let _e315 = p_9;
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

fn sun_shadow(p_10: vec3<f32>, n_4: vec3<f32>, allow_pcss: bool, fast_1tap: bool) -> f32 {
    var p_11: vec3<f32>;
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

    p_11 = p_10;
    n_5 = n_4;
    allow_pcss_1 = allow_pcss;
    fast_1tap_1 = fast_1tap;
    let _e229 = fast_1tap_1;
    let _e230 = frame;
    if ((kMobileFast && !(kThreeCascades)) && (_e229 || (_e230.shadow.w <= 1.5f))) {
        let _e237 = p_11;
        let _e238 = n_5;
        let _e239 = sun_shadow_fast_1tap(_e237, _e238);
        return _e239;
    }
    let _e248 = p_11;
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

fn sun_shadow_pcf(p_12: vec3<f32>, n_6: vec3<f32>) -> f32 {
    var p_13: vec3<f32>;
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

    p_13 = p_12;
    n_7 = n_6;
    let _e231 = p_13;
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
    var early_cutout_t: vec4<f32> = vec4(1f);
    var early_a2c_alpha: f32 = 1f;
    var have_early_cutout: bool = false;
    var local_23: f32;
    var a_fw_e: f32;
    var local_24: f32;
    var swap: f32;
    var has_swap_dither: bool;
    var has_lod_dither: bool = false;
    var door: f32;
    var local_25: bool;
    var s_6: f32;
    var e_4: f32;
    var local_26: bool;
    var bb_up: vec3<f32>;
    var bb_sun: vec3<f32>;
    var bb_to_eye: vec3<f32>;
    var bb_eye_dist: f32;
    var bb_view: vec3<f32>;
    var local_27: vec3<f32>;
    var bb_n: vec3<f32>;
    var local_28: vec3<f32>;
    var bb_sun_col: vec3<f32>;
    var local_29: vec3<f32>;
    var bb_sky_col: vec3<f32>;
    var local_30: vec3<f32>;
    var bb_gnd_col: vec3<f32>;
    var local_31: f32;
    var bb_sh_scale: f32;
    var bb_vc: vec3<f32>;
    var local_32: vec3<f32>;
    var bb_tint: vec3<f32>;
    var bb_albedo: vec3<f32>;
    var bb_ndl: f32;
    var bb_raw_sh: f32 = 1f;
    var local_33: f32;
    var bb_sh_lim: f32;
    var bb_sv: f32;
    var bb_shade: f32;
    var bb_day_bounce: f32;
    var bb_hemi: vec3<f32>;
    var bb_col: vec3<f32>;
    var bb_sss_vis: f32;
    var bb_bsd: f32;
    var local_34: f32;
    var bb_bs: f32;
    var bb_rw: f32;
    var cov_up: vec3<f32>;
    var cov_sun: vec3<f32>;
    var cov_to_eye: vec3<f32>;
    var cov_eye_dist: f32;
    var cov_view: vec3<f32>;
    var local_35: vec3<f32>;
    var cov_n: vec3<f32>;
    var local_36: vec4<f32>;
    var local_37: vec4<f32>;
    var cov_t: vec4<f32>;
    var cvc: vec3<f32>;
    var local_38: f32;
    var cov_ao: f32;
    var local_39: vec3<f32>;
    var cov_sun_col: vec3<f32>;
    var local_40: vec3<f32>;
    var cov_sky_col: vec3<f32>;
    var local_41: vec3<f32>;
    var cov_gnd_col: vec3<f32>;
    var local_42: f32;
    var cov_sh_scale: f32;
    var cov_ndl: f32;
    var cov_raw_sh: f32 = 1f;
    var local_43: f32;
    var cov_sh_lim: f32;
    var cov_shade: f32;
    var cov_is_prop: bool;
    var cov_day_bounce: f32;
    var local_44: vec3<f32>;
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
    var local_45: vec3<f32>;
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
    var local_46: f32;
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
    var local_47: vec3<f32>;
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
    var local_48: vec3<f32>;
    var local_49: vec3<f32>;
    var sun_col: vec3<f32>;
    var local_50: vec3<f32>;
    var sky_col: vec3<f32>;
    var local_51: vec3<f32>;
    var gnd_col: vec3<f32>;
    var local_52: f32;
    var shadow_scale: f32;
    var t_sec: f32;
    var wp: vec2<f32>;
    var t_x: vec3<f32>;
    var t_z: vec3<f32>;
    var t_proj: vec3<f32>;
    var local_53: vec3<f32>;
    var t_hat: vec3<f32>;
    var b_hat: vec3<f32>;
    var has_authored_flow_uv: bool;
    var nw: vec3<f32>;
    var wuv_a: vec2<f32>;
    var wuv_b: vec2<f32>;
    var na: vec2<f32>;
    var local_54: vec2<f32>;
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
    var local_55: vec3<f32>;
    var refl: vec3<f32>;
    var amb_w: vec3<f32>;
    var e_lit: vec3<f32>;
    var local_56: vec3<f32>;
    var c_deep: vec3<f32>;
    var local_57: vec3<f32>;
    var c_shallow: vec3<f32>;
    var c_body: vec3<f32>;
    var c_base: vec3<f32>;
    var sun_above: f32;
    var h_w: vec3<f32>;
    var nh_3: f32;
    var local_58: f32;
    var shade_w: f32;
    var spec_col: vec3<f32>;
    var w_col: vec3<f32>;
    var local_59: i32;
    var hl_cap_w: i32;
    var hl_count_w: i32;
    var hl_night_w: f32;
    var local_60: f32;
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
    var local_61: f32;
    var base_opac: f32;
    var wa: f32;
    var local_62: vec4<f32>;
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
    var local_63: vec4<f32>;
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
    var local_64: f32;
    var rn_spec: f32;
    var r_mod: vec3<f32>;
    var vc: vec3<f32>;
    var local_65: vec3<f32>;
    var vc_1: vec3<f32>;
    var local_66: vec3<f32>;
    var add_col: vec4<f32>;
    var t_sec_1: f32;
    var base_uv: vec2<f32>;
    var f1_: vec4<f32>;
    var f2_: vec4<f32>;
    var op: vec4<f32>;
    var local_67: f32;
    var sun_above_a: f32;
    var foam_lit: vec3<f32>;
    var add_lin: vec3<f32>;
    var a_fw: f32;
    var local_68: f32;
    var bvc: vec3<f32>;
    var local_69: vec3<f32>;
    var n_16: vec3<f32>;
    var spec_slot_is_norm_b: bool = false;
    var explicit_norm_b: bool;
    var sp_avg: vec4<f32>;
    var local_70: f32;
    var local_71: f32;
    var local_72: f32;
    var nm_near: f32;
    var local_73: f32;
    var local_74: f32;
    var local_75: f32;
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
    var local_76: vec3<f32>;
    var n_h0_: vec3<f32>;
    var n_h1_: vec3<f32>;
    var n_m: vec3<f32>;
    var n_l2_: f32;
    var local_77: vec3<f32>;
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
    var local_78: f32;
    var sh_dist_lim: f32;
    var local_79: vec3<f32>;
    var sh_pos: vec3<f32>;
    var local_80: vec3<f32>;
    var s_val: f32;
    var local_81: f32;
    var local_82: f32;
    var shade: f32;
    var local_83: f32;
    var ibl_amb: f32;
    var is_prop_pix: bool;
    var is_veg_pix: bool;
    var local_84: f32;
    var day_bounce: f32;
    var local_85: f32;
    var local_86: f32;
    var amb_day_gain: f32;
    var local_87: vec3<f32>;
    var hemi_amb: vec3<f32>;
    var emissive_force: f32;
    var has_lm: bool;
    var has_em: bool;
    var lm_irrad: vec3<f32> = vec3(0f);
    var lm_gain: f32;
    var is_terrain_or_road: bool;
    var local_88: f32;
    var vcol_a_dark: f32;
    var albedo_shaded: vec3<f32>;
    var local_89: vec3<f32>;
    var sh_amb_mod: vec3<f32>;
    var local_90: f32;
    var ndl_eff: f32;
    var light: vec3<f32>;
    var colour_4: vec3<f32>;
    var is_tree_foliage: bool;
    var is_foliage_sss: bool;
    var sun_elev_fol: f32;
    var sss_vis: f32;
    var bs_d: f32;
    var local_91: f32;
    var back_scatter: f32;
    var rim_wrap: f32;
    var local_92: f32;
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
    var local_93: f32;
    var dirt_road: f32;
    var road_asphalt_w: f32;
    var road_day: f32;
    var nv_road: f32;
    var road_refl_dir: vec3<f32>;
    var rs_dot: f32;
    var rs2_: f32;
    var local_94: f32;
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
    var local_95: vec3<f32>;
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
    var local_96: f32;
    var road_spec_scale: f32;
    var local_97: f32;
    var road_gloss: f32;
    var rp: vec2<f32>;
    var local_98: f32;
    var aa_gloss_cap: f32;
    var eff_gloss: f32;
    var local_99: f32;
    var fres_r: f32;
    var nh_r: f32;
    var nh_r2_: f32;
    var road_sun_vis: f32;
    var local_100: f32;
    var broad_spec: f32;
    var spec_r: f32;
    var local_101: f32;
    var nh_g: f32;
    var fres_g: f32;
    var spec_g: f32;
    var inv_bt: f32;
    var ochre_t: f32;
    var matte_soil: f32;
    var terrain_layer_spec: f32;
    var terrain_layer_gloss: f32;
    var fres: f32;
    var spec: f32;
    var local_102: i32;
    var local_103: i32;
    var hl_cap: i32;
    var hl_count: i32;
    var hl_night: f32;
    var local_104: f32;
    var hl_max_dist: f32;
    var local_105: f32;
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
    var local_106: f32;
    var att_2: f32;
    var edge_2: f32;
    var nl_hl_2: f32;
    var facing_2: f32;
    var local_107: vec3<f32>;
    var hl_road_spec: vec3<f32>;
    var local_108: i32;
    var dyn_cap: i32;
    var dyn_count: i32;
    var dyn_diff: vec3<f32> = vec3(0f);
    var dyn_spec: vec3<f32> = vec3(0f);
    var local_109: f32;
    var w_spec_pow: f32;
    var local_110: f32;
    var local_111: f32;
    var local_112: f32;
    var w_spec_gain: f32;
    var local_113: f32;
    var day_sun_w: f32;
    var i_7: i32 = 0i;
    var lpos: vec3<f32>;
    var radius: f32;
    var to_l: vec3<f32>;
    var d2_3: f32;
    var r2_: f32;
    var dist_3: f32;
    var L: vec3<f32>;
    var ndl_l: f32;
    var ratio: f32;
    var win: f32;
    var att_3: f32;
    var raw_lc: vec3<f32>;
    var is_red_brake: bool;
    var local_114: f32;
    var dyn_day_atten: f32;
    var lcol: vec3<f32>;
    var H_l: vec3<f32>;
    var nh_l: f32;
    var spec_s: f32;
    var lit_flag: f32;
    var em_gain: f32;
    var em_uv_1: vec2<f32>;
    var local_115: vec3<f32>;
    var em_1: vec3<f32>;
    var ip: vec2<f32>;
    var amb: vec3<f32>;
    var local_116: f32;
    var ao_i: f32;
    var crowd_u: f32;
    var c_dark: vec3<f32>;
    var c_light: vec3<f32>;
    var c_def: vec3<f32>;
    var alpha: f32 = 1f;
    var c4_: vec2<f32>;
    var mask_s: vec4<f32>;
    var local_117: f32;
    var mask_val: f32;
    var local_118: f32;
    var noise_v: f32;
    var gain: f32;
    var namp: f32;
    var fade: f32;
    var local_119: f32;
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
    let _e309 = flags;
    if ((((kWorldPassMode != 2i) && (kWorldPassMode != 4i)) && (kWorldPassMode != 5i)) && ((_e309 & kFlagSky) != 0u)) {
        {
            let _e314 = v_position_1;
            let _e316 = draw;
            let _e320 = draw;
            let _e324 = sky_colour(normalize(_e314), normalize(_e316.up.xyz), normalize(_e320.sun.xyz));
            let _e325 = sky_grade(_e324);
            let _e326 = out_rgb(_e325);
            out_color = vec4<f32>(_e326.x, _e326.y, _e326.z, 1f);
            return;
        }
    } else {
        {
            let _e344 = flags;
            let _e349 = blend_2;
            if ((((kWorldPassMode == 2i) || (kWorldPassMode == 4i)) && ((_e344 & kFlagTextured) != 0u)) && (_e349 == kCoverage)) {
                {
                    let _e352 = v_uv0_1;
                    let _e353 = draw;
                    let _e357 = textureSample(albedo_tex, albedo_smp, (_e352 * _e353.tint.xy));
                    early_cutout_t = _e357;
                    if kMobileFast {
                        {
                            let _e358 = early_cutout_t;
                            if (_e358.w >= 0.85f) {
                                local_23 = 1f;
                            } else {
                                let _e363 = early_cutout_t;
                                local_23 = clamp(((_e363.w - 0.36f) * 8f), 0f, 1f);
                            }
                            let _e373 = local_23;
                            early_a2c_alpha = _e373;
                        }
                    } else {
                        {
                            let _e374 = early_cutout_t;
                            let _e376 = fwidth(_e374.w);
                            a_fw_e = clamp(max(_e376, 0.0001f), 0.015f, 0.16f);
                            let _e383 = early_cutout_t;
                            if (_e383.w >= 0.85f) {
                                local_24 = 1f;
                            } else {
                                let _e388 = early_cutout_t;
                                let _e392 = a_fw_e;
                                local_24 = clamp((((_e388.w - 0.42f) / _e392) + 0.5f), 0f, 1f);
                            }
                            let _e400 = local_24;
                            early_a2c_alpha = _e400;
                        }
                    }
                    let _e401 = flags;
                    let _e405 = early_cutout_t;
                    let _e410 = early_a2c_alpha;
                    if ((((_e401 & kFlagAlphaTest) != 0u) && (_e405.w < 0.42f)) || (_e410 <= 0.004f)) {
                        discard;
                    }
                    have_early_cutout = true;
                }
            }
            let _e415 = draw;
            swap = _e415.sun.w;
            let _e419 = swap;
            let _e422 = swap;
            has_swap_dither = ((_e419 < 1.5f) || (_e422 > 2.5f));
            let _e429 = frame;
            if (_e429.world_fade.y > 0f) {
                {
                    let _e434 = flags;
                    if ((_e434 & kFlagBillboard) != 0u) {
                        {
                            let _e438 = v_fade_1;
                            let _e442 = v_fade_1;
                            has_lod_dither = ((_e438.x < 0.999f) || (_e442.y > 0.001f));
                        }
                    } else {
                        if (kWorldPassMode != 4i) {
                            {
                                let _e449 = flags;
                                if ((_e449 & kFlagLodNear) != 0u) {
                                    {
                                        let _e453 = v_fade_1;
                                        has_lod_dither = (_e453.x > 0.001f);
                                    }
                                } else {
                                    let _e457 = flags;
                                    if ((_e457 & kFlagLodFar) != 0u) {
                                        {
                                            let _e461 = v_fade_1;
                                            let _e465 = v_fade_1;
                                            has_lod_dither = ((_e461.y > 0.001f) || (_e465.x < 0.999f));
                                        }
                                    } else {
                                        let _e470 = flags;
                                        if ((_e470 & kFlagLodOne) != 0u) {
                                            {
                                                let _e474 = v_fade_1;
                                                has_lod_dither = (_e474.y > 0.001f);
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
            let _e478 = has_swap_dither;
            let _e479 = has_lod_dither;
            if (_e478 || _e479) {
                {
                    let _e481 = dither_threshold();
                    door = _e481;
                    let _e483 = swap;
                    if (_e483 < 1.5f) {
                        let _e486 = door;
                        let _e487 = swap;
                        local_25 = (_e486 >= _e487);
                    } else {
                        let _e489 = swap;
                        let _e492 = door;
                        let _e493 = swap;
                        local_25 = ((_e489 > 2.5f) && (_e492 < (_e493 - 3f)));
                    }
                    let _e499 = local_25;
                    if _e499 {
                        discard;
                    }
                    let _e500 = flags;
                    let _e504 = frame;
                    if (((_e500 & kFlagBillboard) != 0u) && (_e504.world_fade.y > 0f)) {
                        {
                            let _e510 = door;
                            let _e511 = v_fade_1;
                            let _e514 = door;
                            let _e515 = v_fade_1;
                            if ((_e510 >= _e511.x) || (_e514 < _e515.y)) {
                                discard;
                            }
                        }
                    } else {
                        let _e521 = flags;
                        let _e531 = frame;
                        if (((kWorldPassMode != 4i) && ((_e521 & 896u) != 0u)) && (_e531.world_fade.y > 0f)) {
                            {
                                let _e537 = v_fade_1;
                                s_6 = _e537.x;
                                let _e540 = v_fade_1;
                                e_4 = _e540.y;
                                let _e543 = flags;
                                if ((_e543 & kFlagLodNear) != 0u) {
                                    let _e547 = door;
                                    let _e548 = s_6;
                                    local_26 = (_e547 < _e548);
                                } else {
                                    let _e550 = door;
                                    let _e551 = e_4;
                                    let _e553 = flags;
                                    let _e557 = door;
                                    let _e558 = s_6;
                                    local_26 = ((_e550 < _e551) || (((_e553 & kFlagLodFar) != 0u) && (_e557 >= _e558)));
                                }
                                let _e563 = local_26;
                                if _e563 {
                                    discard;
                                }
                            }
                        }
                    }
                }
            }
            if (kWorldPassMode == 4i) {
                {
                    let _e566 = draw;
                    bb_up = _e566.up.xyz;
                    let _e570 = draw;
                    bb_sun = _e570.sun.xyz;
                    let _e574 = frame;
                    let _e577 = v_position_1;
                    bb_to_eye = (_e574.eye.xyz - _e577);
                    let _e580 = bb_to_eye;
                    bb_eye_dist = length(_e580);
                    let _e583 = bb_to_eye;
                    let _e584 = bb_eye_dist;
                    bb_view = vec3<f32>((_e583 / vec3(max(_e584, 0.0001f))));
                    let _e591 = v_normal_1;
                    let _e592 = v_normal_1;
                    if (dot(_e591, _e592) > 0.00000001f) {
                        let _e596 = v_normal_1;
                        local_27 = normalize(_e596);
                    } else {
                        let _e598 = bb_up;
                        local_27 = _e598;
                    }
                    let _e600 = local_27;
                    bb_n = _e600;
                    let _e602 = frame;
                    if (_e602.sun_color.w >= 0f) {
                        let _e607 = frame;
                        local_28 = _e607.sun_color.xyz;
                    } else {
                        local_28 = kSunColour;
                    }
                    let _e611 = local_28;
                    bb_sun_col = _e611;
                    let _e613 = frame;
                    if (_e613.sun_color.w >= 0f) {
                        let _e618 = frame;
                        local_29 = _e618.sky_color.xyz;
                    } else {
                        local_29 = kSkyColour;
                    }
                    let _e622 = local_29;
                    bb_sky_col = _e622;
                    let _e624 = frame;
                    if (_e624.sun_color.w >= 0f) {
                        let _e629 = frame;
                        local_30 = _e629.ground_color.xyz;
                    } else {
                        local_30 = kGroundColour;
                    }
                    let _e633 = local_30;
                    bb_gnd_col = _e633;
                    let _e635 = frame;
                    if (_e635.track_light_color.w > 0.5f) {
                        let _e640 = bb_sun_col;
                        let _e641 = frame;
                        bb_sun_col = (_e640 * _e641.track_light_color.xyz);
                    }
                    let _e645 = frame;
                    if (_e645.track_dark_color.w > 0.001f) {
                        {
                            let _e650 = bb_gnd_col;
                            let _e651 = frame;
                            let _e654 = frame;
                            bb_gnd_col = mix(_e650, _e651.track_dark_color.xyz, vec3(clamp(_e654.track_dark_color.w, 0f, 1f)));
                        }
                    }
                    let _e662 = frame;
                    if (_e662.sun_color.w >= 0f) {
                        let _e667 = frame;
                        local_31 = clamp(_e667.sun_color.w, 0f, 1f);
                    } else {
                        let _e673 = frame;
                        local_31 = clamp(_e673.shadow.z, 0f, 1f);
                    }
                    let _e680 = local_31;
                    bb_sh_scale = _e680;
                    let _e682 = v_colour_1;
                    bb_vc = max(_e682.xyz, vec3(0f));
                    if kMobileFast {
                        let _e688 = bb_vc;
                        let _e691 = bb_vc;
                        local_32 = (_e688 * mix(vec3(1f), sqrt(_e691), vec3(0.7f)));
                    } else {
                        let _e697 = bb_vc;
                        local_32 = pow(_e697, vec3(1.35f));
                    }
                    let _e702 = local_32;
                    bb_tint = _e702;
                    let _e704 = early_cutout_t;
                    let _e707 = bb_tint;
                    bb_albedo = (_e704.xyz * (1.85f * _e707));
                    let _e711 = bb_n;
                    let _e712 = bb_sun;
                    bb_ndl = max(dot(_e711, _e712), 0f);
                    let _e721 = frame;
                    if ((kMobileFast && !(kThreeCascades)) && (_e721.shadow.w <= 1.5f)) {
                        local_33 = 240f;
                    } else {
                        local_33 = 420f;
                    }
                    let _e730 = local_33;
                    bb_sh_lim = _e730;
                    let _e732 = bb_sh_scale;
                    let _e737 = bb_eye_dist;
                    let _e738 = bb_sh_lim;
                    if ((_e732 > 0.001f) && ((!(kMobileFast) || kThreeCascades) || (_e737 < _e738))) {
                        {
                            let _e742 = v_position_1;
                            let _e743 = bb_up;
                            let _e746 = sun_shadow(_e742, _e743, false, true);
                            bb_sv = _e746;
                            let _e750 = bb_sv;
                            bb_raw_sh = mix(0.32f, 1f, _e750);
                        }
                    }
                    let _e753 = bb_raw_sh;
                    let _e754 = bb_sh_scale;
                    bb_shade = mix(1f, _e753, _e754);
                    let _e760 = bb_up;
                    let _e761 = bb_sun;
                    let _e765 = frame;
                    bb_day_bounce = (smoothstep(-0.02f, 0.18f, dot(_e760, _e761)) * (1f - clamp(_e765.sky_color.w, 0f, 1f)));
                    let _e774 = bb_gnd_col;
                    let _e775 = bb_sky_col;
                    let _e778 = bb_n;
                    let _e779 = bb_up;
                    let _e787 = bb_day_bounce;
                    bb_hemi = (mix(_e774, _e775, vec3((0.5f + (0.5f * dot(_e778, _e779))))) * mix(1f, 1.24f, _e787));
                    let _e791 = bb_albedo;
                    let _e792 = bb_sun_col;
                    let _e795 = bb_day_bounce;
                    let _e798 = bb_ndl;
                    let _e800 = bb_shade;
                    let _e802 = bb_hemi;
                    let _e805 = draw;
                    bb_col = ((_e791 * ((((_e792 * mix(1f, 1.36f, _e795)) * _e798) * _e800) + _e802)) * _e805.up.w);
                    let _e812 = bb_up;
                    let _e813 = bb_sun;
                    bb_sss_vis = smoothstep(0.02f, 0.22f, clamp(dot(_e812, _e813), 0f, 1f));
                    let _e820 = bb_sss_vis;
                    if (_e820 > 0.001f) {
                        {
                            let _e823 = bb_view;
                            let _e824 = bb_sun;
                            bb_bsd = clamp(dot(_e823, -(_e824)), 0f, 1f);
                            if kMobileFast {
                                let _e831 = bb_bsd;
                                let _e832 = bb_bsd;
                                local_34 = (_e831 * _e832);
                            } else {
                                let _e834 = bb_bsd;
                                local_34 = pow(_e834, 1.8f);
                            }
                            let _e838 = local_34;
                            bb_bs = _e838;
                            let _e840 = bb_n;
                            let _e842 = bb_sun;
                            bb_rw = clamp(((dot(-(_e840), _e842) * 0.5f) + 0.5f), 0f, 1f);
                            let _e852 = bb_col;
                            let _e853 = bb_albedo;
                            let _e858 = frame;
                            let _e863 = bb_sun_col;
                            let _e865 = bb_bs;
                            let _e868 = bb_rw;
                            let _e875 = bb_shade;
                            let _e879 = bb_sss_vis;
                            let _e882 = draw;
                            bb_col = (_e852 + ((((((_e853 * (vec3<f32>(1.26f, 1.08f, 0.74f) * _e858.mat_foliage_water.xyz)) * _e863) * ((_e865 * 0.62f) + (_e868 * 0.38f))) * mix(0.5f, 1f, _e875)) * (0.66f * _e879)) * _e882.up.w));
                        }
                    }
                    let _e887 = bb_col;
                    let _e888 = bb_eye_dist;
                    let _e889 = bb_view;
                    let _e891 = bb_up;
                    let _e892 = bb_sun;
                    let _e893 = apply_haze_dir(_e887, _e888, -(_e889), _e891, _e892);
                    bb_col = _e893;
                    let _e894 = bb_col;
                    let _e895 = out_rgb(_e894);
                    let _e896 = early_a2c_alpha;
                    out_color = vec4<f32>(_e895.x, _e895.y, _e895.z, _e896);
                    return;
                }
            } else {
                if (kMobileFast && (kWorldPassMode == 2i)) {
                    {
                        let _e904 = draw;
                        cov_up = _e904.up.xyz;
                        let _e908 = draw;
                        cov_sun = _e908.sun.xyz;
                        let _e912 = frame;
                        let _e915 = v_position_1;
                        cov_to_eye = (_e912.eye.xyz - _e915);
                        let _e918 = cov_to_eye;
                        cov_eye_dist = length(_e918);
                        let _e921 = cov_to_eye;
                        let _e922 = cov_eye_dist;
                        cov_view = vec3<f32>((_e921 / vec3(max(_e922, 0.0001f))));
                        let _e929 = v_normal_1;
                        let _e930 = v_normal_1;
                        if (dot(_e929, _e930) > 0.00000001f) {
                            let _e934 = v_normal_1;
                            local_35 = normalize(_e934);
                        } else {
                            let _e936 = cov_up;
                            local_35 = _e936;
                        }
                        let _e938 = local_35;
                        cov_n = _e938;
                        let _e940 = cov_n;
                        let _e941 = cov_view;
                        if (dot(_e940, _e941) < 0f) {
                            let _e945 = cov_n;
                            cov_n = -(_e945);
                        }
                        let _e947 = have_early_cutout;
                        if _e947 {
                            let _e948 = early_cutout_t;
                            local_37 = _e948;
                        } else {
                            let _e949 = flags;
                            if ((_e949 & kFlagTextured) != 0u) {
                                let _e953 = v_uv0_1;
                                let _e954 = draw;
                                let _e958 = textureSample(albedo_tex, albedo_smp, (_e953 * _e954.tint.xy));
                                local_36 = _e958;
                            } else {
                                let _e959 = draw;
                                let _e961 = _e959.tint.xyz;
                                local_36 = vec4<f32>(_e961.x, _e961.y, _e961.z, 1f);
                            }
                            let _e968 = local_36;
                            local_37 = _e968;
                        }
                        let _e970 = local_37;
                        cov_t = _e970;
                        let _e972 = flags;
                        if ((_e972 & kFlagVertexLit) != 0u) {
                            {
                                let _e976 = v_colour_1;
                                cvc = max(_e976.xyz, vec3(0f));
                                let _e982 = cov_t;
                                let _e984 = cov_t;
                                let _e986 = cvc;
                                let _e987 = cvc;
                                let _e989 = (_e984.xyz * (_e986 * _e987));
                                cov_t.x = _e989.x;
                                cov_t.y = _e989.y;
                                cov_t.z = _e989.z;
                            }
                        }
                        let _e996 = flags;
                        if ((_e996 & kFlagAoMap) != 0u) {
                            let _e1002 = v_uv2_1;
                            let _e1003 = textureSample(ao_map_tex, ao_map_smp, _e1002);
                            local_38 = (0.05f + (0.95f * _e1003.y));
                        } else {
                            local_38 = 1f;
                        }
                        let _e1009 = local_38;
                        cov_ao = _e1009;
                        let _e1011 = frame;
                        if (_e1011.sun_color.w >= 0f) {
                            let _e1016 = frame;
                            local_39 = _e1016.sun_color.xyz;
                        } else {
                            local_39 = kSunColour;
                        }
                        let _e1020 = local_39;
                        cov_sun_col = _e1020;
                        let _e1022 = frame;
                        if (_e1022.sun_color.w >= 0f) {
                            let _e1027 = frame;
                            local_40 = _e1027.sky_color.xyz;
                        } else {
                            local_40 = kSkyColour;
                        }
                        let _e1031 = local_40;
                        cov_sky_col = _e1031;
                        let _e1033 = frame;
                        if (_e1033.sun_color.w >= 0f) {
                            let _e1038 = frame;
                            local_41 = _e1038.ground_color.xyz;
                        } else {
                            local_41 = kGroundColour;
                        }
                        let _e1042 = local_41;
                        cov_gnd_col = _e1042;
                        let _e1044 = frame;
                        if (_e1044.track_light_color.w > 0.5f) {
                            let _e1049 = cov_sun_col;
                            let _e1050 = frame;
                            cov_sun_col = (_e1049 * _e1050.track_light_color.xyz);
                        }
                        let _e1054 = frame;
                        if (_e1054.track_dark_color.w > 0.001f) {
                            {
                                let _e1059 = cov_gnd_col;
                                let _e1060 = frame;
                                let _e1063 = frame;
                                cov_gnd_col = mix(_e1059, _e1060.track_dark_color.xyz, vec3(clamp(_e1063.track_dark_color.w, 0f, 1f)));
                            }
                        }
                        let _e1071 = frame;
                        if (_e1071.sun_color.w >= 0f) {
                            let _e1076 = frame;
                            local_42 = clamp(_e1076.sun_color.w, 0f, 1f);
                        } else {
                            let _e1082 = frame;
                            local_42 = clamp(_e1082.shadow.z, 0f, 1f);
                        }
                        let _e1089 = local_42;
                        cov_sh_scale = _e1089;
                        let _e1091 = cov_n;
                        let _e1092 = cov_sun;
                        cov_ndl = max(dot(_e1091, _e1092), 0f);
                        let _e1100 = frame;
                        if (!(kThreeCascades) && (_e1100.shadow.w <= 1.5f)) {
                            local_43 = 240f;
                        } else {
                            local_43 = 420f;
                        }
                        let _e1109 = local_43;
                        cov_sh_lim = _e1109;
                        let _e1111 = cov_sh_scale;
                        let _e1114 = cov_ndl;
                        let _e1118 = cov_eye_dist;
                        let _e1119 = cov_sh_lim;
                        if (((_e1111 > 0.001f) && (_e1114 > 0f)) && (kThreeCascades || (_e1118 < _e1119))) {
                            {
                                let _e1123 = v_position_1;
                                let _e1124 = cov_n;
                                let _e1127 = sun_shadow(_e1123, _e1124, false, true);
                                cov_raw_sh = _e1127;
                            }
                        }
                        let _e1129 = cov_raw_sh;
                        let _e1130 = cov_sh_scale;
                        cov_shade = mix(1f, _e1129, _e1130);
                        let _e1133 = flags;
                        cov_is_prop = ((_e1133 & 896u) != 0u);
                        let _e1146 = cov_up;
                        let _e1147 = cov_sun;
                        let _e1151 = frame;
                        cov_day_bounce = (smoothstep(-0.02f, 0.18f, dot(_e1146, _e1147)) * (1f - clamp(_e1151.sky_color.w, 0f, 1f)));
                        let _e1160 = cov_is_prop;
                        if _e1160 {
                            let _e1162 = cov_sky_col;
                            let _e1165 = cov_gnd_col;
                            local_44 = ((0.7f * _e1162) + (0.3f * _e1165));
                        } else {
                            let _e1168 = cov_gnd_col;
                            let _e1169 = cov_sky_col;
                            let _e1172 = cov_n;
                            let _e1173 = cov_up;
                            local_44 = mix(_e1168, _e1169, vec3((0.5f + (0.5f * dot(_e1172, _e1173)))));
                        }
                        let _e1180 = local_44;
                        let _e1183 = cov_day_bounce;
                        cov_hemi = (_e1180 * mix(1f, 1.24f, _e1183));
                        let _e1187 = cov_t;
                        let _e1189 = cov_sun_col;
                        let _e1192 = cov_day_bounce;
                        let _e1195 = cov_ndl;
                        let _e1197 = cov_shade;
                        let _e1199 = cov_hemi;
                        let _e1201 = cov_ao;
                        let _e1204 = draw;
                        cov_col = ((_e1187.xyz * (((((_e1189 * mix(1f, 1.36f, _e1192)) * _e1195) * _e1197) + _e1199) * _e1201)) * _e1204.up.w);
                        let _e1209 = flags;
                        if ((_e1209 & 393216u) == 393216u) {
                            {
                                let _e1220 = cov_up;
                                let _e1221 = cov_sun;
                                cov_sss_vis = smoothstep(0.02f, 0.22f, clamp(dot(_e1220, _e1221), 0f, 1f));
                                let _e1228 = cov_sss_vis;
                                if (_e1228 > 0.001f) {
                                    {
                                        let _e1231 = cov_view;
                                        let _e1232 = cov_sun;
                                        cbsd = clamp(dot(_e1231, -(_e1232)), 0f, 1f);
                                        let _e1239 = cbsd;
                                        let _e1240 = cbsd;
                                        cbs = (_e1239 * _e1240);
                                        let _e1243 = cov_n;
                                        let _e1245 = cov_sun;
                                        crw = clamp(((dot(-(_e1243), _e1245) * 0.5f) + 0.5f), 0f, 1f);
                                        let _e1255 = cov_col;
                                        let _e1256 = cov_t;
                                        let _e1262 = frame;
                                        let _e1267 = cov_sun_col;
                                        let _e1269 = cbs;
                                        let _e1272 = crw;
                                        let _e1279 = cov_shade;
                                        let _e1283 = cov_sss_vis;
                                        let _e1286 = cov_ao;
                                        let _e1288 = draw;
                                        cov_col = (_e1255 + (((((((_e1256.xyz * (vec3<f32>(1.26f, 1.08f, 0.74f) * _e1262.mat_foliage_water.xyz)) * _e1267) * ((_e1269 * 0.62f) + (_e1272 * 0.38f))) * mix(0.5f, 1f, _e1279)) * (0.72f * _e1283)) * _e1286) * _e1288.up.w));
                                    }
                                }
                            }
                        }
                        let _e1296 = cov_eye_dist;
                        if ((!(kEnvProbe) && !(kWorldDayOnly)) && (_e1296 < 42f)) {
                            {
                                let _e1300 = headlights;
                                chl_count = min(i32((_e1300.count_night.x + 0.5f)), 2i);
                                let _e1309 = headlights;
                                chl_night = _e1309.count_night.y;
                                let _e1313 = chl_count;
                                let _e1316 = chl_night;
                                if ((_e1313 > 0i) && (_e1316 > 0.02f)) {
                                    {
                                        loop {
                                            let _e1325 = i_4;
                                            let _e1326 = chl_count;
                                            if !((_e1325 < _e1326)) {
                                                break;
                                            }
                                            {
                                                let _e1332 = i_4;
                                                let _e1335 = headlights.beams[_e1332];
                                                origin = _e1335.origin_range.xyz;
                                                let _e1339 = i_4;
                                                let _e1342 = headlights.beams[_e1339];
                                                range = _e1342.origin_range.w;
                                                let _e1346 = v_position_1;
                                                let _e1347 = origin;
                                                to_p = (_e1346 - _e1347);
                                                let _e1350 = to_p;
                                                let _e1351 = to_p;
                                                d2_ = dot(_e1350, _e1351);
                                                let _e1354 = d2_;
                                                let _e1355 = range;
                                                let _e1356 = range;
                                                let _e1359 = d2_;
                                                if ((_e1354 >= (_e1355 * _e1356)) || (_e1359 < 0.04f)) {
                                                    continue;
                                                }
                                                let _e1363 = to_p;
                                                let _e1364 = i_4;
                                                let _e1367 = headlights.beams[_e1364];
                                                if (dot(_e1363, _e1367.dir_power.xyz) <= 0.15f) {
                                                    continue;
                                                }
                                                let _e1373 = i_4;
                                                let _e1376 = headlights.beams[_e1373];
                                                let _e1378 = v_position_1;
                                                c_11 = (_e1376.proj * vec4<f32>(_e1378.x, _e1378.y, _e1378.z, 1f));
                                                let _e1386 = c_11;
                                                if (_e1386.w <= 0.05f) {
                                                    continue;
                                                }
                                                let _e1390 = c_11;
                                                let _e1392 = c_11;
                                                buv = (((_e1390.xy / vec2(_e1392.w)) * 0.5f) + vec2(0.5f));
                                                let _e1402 = buv;
                                                let _e1406 = buv;
                                                let _e1411 = buv;
                                                let _e1416 = buv;
                                                if ((((_e1402.x <= 0f) || (_e1406.x >= 1f)) || (_e1411.y <= 0f)) || (_e1416.y >= 1f)) {
                                                    continue;
                                                }
                                                let _e1421 = buv;
                                                let _e1422 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e1421);
                                                ck = _e1422;
                                                let _e1424 = ck;
                                                let _e1426 = ck;
                                                let _e1429 = ck;
                                                let _e1432 = ck;
                                                pat = (max(max(_e1424.x, _e1426.y), _e1429.z) * max(_e1432.w, 0.25f));
                                                let _e1438 = d2_;
                                                dist = sqrt(_e1438);
                                                let _e1442 = dist;
                                                let _e1443 = range;
                                                att_u = clamp(f32((1f - (_e1442 / _e1443))), 0f, 1f);
                                                let _e1451 = att_u;
                                                let _e1452 = att_u;
                                                att = (_e1451 * sqrt(_e1452));
                                                let _e1458 = buv;
                                                let _e1465 = buv;
                                                let _e1473 = buv;
                                                let _e1481 = buv;
                                                edge = (((smoothstep(0f, 0.22f, f32(_e1458.x)) * (1f - smoothstep(0.78f, 1f, f32(_e1465.x)))) * smoothstep(0f, 0.16f, f32(_e1473.y))) * (1f - smoothstep(0.84f, 1f, f32(_e1481.y))));
                                                let _e1488 = cov_n;
                                                let _e1489 = to_p;
                                                let _e1491 = dist;
                                                nl_hl = dot(_e1488, vec3<f32>((-(_e1489) / vec3(_e1491))));
                                                let _e1500 = nl_hl;
                                                let _e1504 = nl_hl;
                                                facing = (smoothstep(-0.05f, 0.04f, _e1500) * mix(0.28f, 1f, clamp(_e1504, 0f, 1f)));
                                                let _e1511 = chl_sum;
                                                let _e1512 = i_4;
                                                let _e1515 = headlights.beams[_e1512];
                                                let _e1523 = pat;
                                                let _e1525 = att;
                                                let _e1527 = edge;
                                                let _e1529 = facing;
                                                let _e1531 = i_4;
                                                let _e1534 = headlights.beams[_e1531];
                                                chl_sum = (_e1511 + ((((((_e1515.color.xyz * vec3<f32>(1f, 0.97f, 0.9f)) * _e1523) * _e1525) * _e1527) * _e1529) * _e1534.dir_power.w));
                                            }
                                            continuing {
                                                let _e1329 = i_4;
                                                i_4 = (_e1329 + 1i);
                                            }
                                        }
                                        let _e1539 = chl_sum;
                                        let _e1542 = chl_sum;
                                        chl_sum = (_e1539 / (vec3(1f) + (_e1542 * 0.22f)));
                                        let _e1547 = cov_col;
                                        let _e1548 = cov_t;
                                        let _e1550 = chl_sum;
                                        let _e1552 = chl_night;
                                        let _e1554 = draw;
                                        cov_col = (_e1547 + (((_e1548.xyz * _e1550) * _e1552) * _e1554.up.w));
                                    }
                                }
                            }
                        }
                        let _e1559 = flags;
                        if ((_e1559 & kFlagEmissiveMap) != 0u) {
                            {
                                let _e1563 = draw;
                                let _e1566 = draw;
                                em_f = clamp(((_e1563.params.z - floor((_e1566.params.z + 0.01f))) / 0.45f), 0f, 1f);
                                let _e1579 = v_emissive_thresh_1;
                                let _e1582 = v_emissive_thresh_1;
                                let _e1585 = frame;
                                let _e1589 = em_f;
                                em_g = max(smoothstep((_e1579 - 0.04f), (_e1582 + 0.04f), _e1585.sky_color.w), _e1589);
                                let _e1592 = em_g;
                                if (_e1592 > 0.002f) {
                                    {
                                        let _e1595 = v_uv0_1;
                                        let _e1596 = draw;
                                        em_uv = (_e1595 * _e1596.tint.xy);
                                        let _e1601 = flags;
                                        if ((_e1601 & kFlagLightMap) != 0u) {
                                            let _e1605 = em_uv;
                                            let _e1606 = textureSample(layer_c_tex, layer_c_smp, _e1605);
                                            local_45 = _e1606.xyz;
                                        } else {
                                            let _e1608 = em_uv;
                                            let _e1609 = textureSample(light_map_tex, light_map_smp, _e1608);
                                            local_45 = _e1609.xyz;
                                        }
                                        let _e1612 = local_45;
                                        em = _e1612;
                                        let _e1614 = cov_col;
                                        let _e1615 = em;
                                        let _e1616 = em_g;
                                        let _e1619 = frame;
                                        let _e1624 = draw;
                                        cov_col = (_e1614 + (((_e1615 * _e1616) * (1.6f * _e1619.mat_water_shallow.w)) * _e1624.up.w));
                                    }
                                }
                            }
                        }
                        let _e1629 = cov_col;
                        let _e1630 = cov_eye_dist;
                        let _e1631 = cov_view;
                        let _e1633 = cov_up;
                        let _e1634 = cov_sun;
                        let _e1635 = apply_haze_dir(_e1629, _e1630, -(_e1631), _e1633, _e1634);
                        cov_col = _e1635;
                        let _e1636 = cov_col;
                        let _e1637 = out_rgb(_e1636);
                        let _e1638 = early_a2c_alpha;
                        out_color = vec4<f32>(_e1637.x, _e1637.y, _e1637.z, _e1638);
                        return;
                    }
                } else {
                    {
                        let _e1645 = flags;
                        if ((kWorldPassMode != 2i) && ((_e1645 & kFlagUnlitVertexColor) != 0u)) {
                            {
                                let _e1650 = flags;
                                if ((_e1650 & kFlagTextured) != 0u) {
                                    {
                                        let _e1654 = draw;
                                        up_led = normalize(_e1654.up.xyz);
                                        let _e1659 = draw;
                                        sun_led = normalize(_e1659.sun.xyz);
                                        let _e1664 = frame;
                                        t_led = max(_e1664.env_basis_x.w, 0f);
                                        let _e1670 = draw;
                                        mask_rep = clamp(_e1670.tint.z, 4f, 128f);
                                        let _e1677 = v_uv0_1;
                                        anim_uv = _e1677;
                                        let _e1681 = draw;
                                        if (_e1681.tint.w < 1.5f) {
                                            {
                                                let _e1690 = t_led;
                                                if (_e1690 < 1.5f) {
                                                    {
                                                        row_idx = 0i;
                                                        let _e1696 = t_led;
                                                        beat = (1f + (0.3f * exp((-(fract((_e1696 / 1.5f))) * 4f))));
                                                    }
                                                } else {
                                                    let _e1706 = t_led;
                                                    if (_e1706 < 3f) {
                                                        {
                                                            row_idx = 1i;
                                                            let _e1712 = t_led;
                                                            beat = (1f + (0.3f * exp((-(fract(((_e1712 - 1.5f) / 1.5f))) * 4f))));
                                                        }
                                                    } else {
                                                        let _e1724 = t_led;
                                                        if (_e1724 < 4f) {
                                                            {
                                                                row_idx = 2i;
                                                                let _e1730 = t_led;
                                                                beat = (1.05f + (0.38f * exp((-(fract(_e1730)) * 4.5f))));
                                                            }
                                                        } else {
                                                            let _e1738 = t_led;
                                                            if (_e1738 < 5f) {
                                                                {
                                                                    row_idx = 3i;
                                                                    let _e1744 = t_led;
                                                                    beat = (1.1f + (0.42f * exp((-(fract(_e1744)) * 4.5f))));
                                                                }
                                                            } else {
                                                                let _e1752 = t_led;
                                                                if (_e1752 < 6f) {
                                                                    {
                                                                        row_idx = 4i;
                                                                        let _e1758 = t_led;
                                                                        beat = (1.15f + (0.48f * exp((-(fract(_e1758)) * 4.5f))));
                                                                    }
                                                                } else {
                                                                    let _e1766 = t_led;
                                                                    if (_e1766 < 10.5f) {
                                                                        {
                                                                            let _e1770 = t_led;
                                                                            row_idx = (5i + i32(floor((fract((_e1770 * 2.5f)) * 2f))));
                                                                            let _e1781 = t_led;
                                                                            beat = (1.25f + (0.3f * sin((_e1781 * 15.707963f))));
                                                                        }
                                                                    } else {
                                                                        {
                                                                            row_idx = 7i;
                                                                            let _e1790 = t_led;
                                                                            beat = (0.95f + (0.08f * sin((_e1790 * 2.2f))));
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e1796 = v_uv0_1;
                                                let _e1798 = v_uv0_1;
                                                let _e1800 = row_idx;
                                                anim_uv = vec2<f32>(_e1796.x, fract((_e1798.y + (f32(_e1800) * 0.125f))));
                                                let _e1808 = beat;
                                                emissive_boost = (1.55f * _e1808);
                                            }
                                        } else {
                                            {
                                                let _e1810 = t_led;
                                                let _e1813 = floor((_e1810 * 0.75f));
                                                frame_idx = i32((_e1813 - (floor((_e1813 / 16f)) * 16f)));
                                                let _e1821 = frame_idx;
                                                col_i = (_e1821 % 8i);
                                                let _e1825 = frame_idx;
                                                row_i = (_e1825 / 8i);
                                                let _e1829 = v_uv0_1;
                                                let _e1831 = col_i;
                                                let _e1837 = v_uv0_1;
                                                let _e1839 = row_i;
                                                anim_uv = vec2<f32>(fract((_e1829.x + (f32(_e1831) * 0.125f))), fract((_e1837.y + (f32(_e1839) * 0.5f))));
                                                emissive_boost = 1.3f;
                                            }
                                        }
                                        let _e1847 = anim_uv;
                                        let _e1848 = textureSample(albedo_tex, albedo_smp, _e1847);
                                        led_rgb = _e1848.xyz;
                                        let _e1851 = flags;
                                        if ((_e1851 & kFlagVertexBlend) != 0u) {
                                            {
                                                let _e1855 = v_uv0_1;
                                                let _e1856 = mask_rep;
                                                let _e1858 = textureSample(layer_b_tex, layer_b_smp, (_e1855 * _e1856));
                                                mask_rgb = _e1858.xyz;
                                                let _e1861 = mask_rgb;
                                                mask_luma = clamp(dot(_e1861, vec3(0.3333f)), 0f, 1f);
                                                let _e1869 = led_rgb;
                                                let _e1872 = mask_luma;
                                                led_rgb = (_e1869 * mix(0.62f, 1.18f, _e1872));
                                            }
                                        }
                                        let _e1875 = led_rgb;
                                        let _e1876 = emissive_boost;
                                        let _e1878 = draw;
                                        led_col = ((_e1875 * _e1876) * _e1878.up.w);
                                        let _e1883 = led_col;
                                        let _e1884 = v_position_1;
                                        let _e1885 = up_led;
                                        let _e1886 = sun_led;
                                        let _e1887 = apply_haze(_e1883, _e1884, _e1885, _e1886);
                                        led_col = _e1887;
                                        let _e1888 = led_col;
                                        let _e1889 = out_rgb(_e1888);
                                        if kLinearOut {
                                            local_46 = 0f;
                                        } else {
                                            local_46 = 1f;
                                        }
                                        let _e1893 = local_46;
                                        out_color = vec4<f32>(_e1889.x, _e1889.y, _e1889.z, _e1893);
                                        return;
                                    }
                                } else {
                                    let _e1898 = draw;
                                    if (_e1898.params.w > 1.5f) {
                                        {
                                            let _e1903 = v_colour_1;
                                            t_lo = clamp(((_e1903.x - 0.17255f) / 0.58039f), 0f, 1f);
                                            let _e1917 = t_lo;
                                            g_expected = (0.57647f + (0.06667f * _e1917));
                                            let _e1921 = g_expected;
                                            let _e1922 = v_colour_1;
                                            t_hi = clamp(((_e1921 - _e1922.y) / 0.4902f), 0f, 1f);
                                            let _e1934 = t_lo;
                                            let _e1935 = t_hi;
                                            u_heat = (0.5f * (_e1934 + _e1935));
                                            let _e1959 = srgb_green;
                                            let _e1960 = srgb_yellow;
                                            let _e1963 = u_heat;
                                            srgb_col = mix(_e1959, _e1960, vec3(smoothstep(0f, 0.48f, _e1963)));
                                            let _e1968 = srgb_col;
                                            let _e1969 = srgb_orange;
                                            let _e1972 = u_heat;
                                            srgb_col = mix(_e1968, _e1969, vec3(smoothstep(0.46f, 0.76f, _e1972)));
                                            let _e1976 = srgb_col;
                                            let _e1977 = srgb_red;
                                            let _e1980 = u_heat;
                                            srgb_col = mix(_e1976, _e1977, vec3(smoothstep(0.72f, 1f, _e1980)));
                                            let _e1988 = v_uv0_1;
                                            au = abs(_e1988.x);
                                            let _e1992 = v_uv0_1;
                                            let _e1994 = au;
                                            let _e1995 = kChevronSweep;
                                            chev_s = (_e1992.y + (_e1994 * _e1995));
                                            let _e1999 = chev_s;
                                            let _e2000 = kChevronPitch;
                                            cell_u = (_e1999 / _e2000);
                                            let _e2003 = cell_u;
                                            phase = f32(fract(_e2003));
                                            let _e2007 = cell_u;
                                            let _e2008 = fwidth(_e2007);
                                            aa_s = max(_e2008, 0.012f);
                                            let _e2012 = v_uv0_1;
                                            let _e2014 = fwidth(_e2012.x);
                                            aa_u = f32(max(_e2014, 0.014f));
                                            let _e2021 = aa_u;
                                            let _e2024 = aa_u;
                                            let _e2026 = au;
                                            lat_ribbon = (1f - smoothstep((0.6f - _e2021), (0.96f + _e2024), _e2026));
                                            let _e2033 = au;
                                            spine_soft = (1f - smoothstep(0f, 0.72f, _e2033));
                                            let _e2038 = aa_u;
                                            let _e2041 = au;
                                            let _e2046 = aa_u;
                                            let _e2048 = au;
                                            edge_frame = (smoothstep((0.76f - _e2038), 0.88f, _e2041) * (1f - smoothstep(0.9f, (0.98f + _e2046), _e2048)));
                                            let _e2053 = au;
                                            wing_taper = (_e2053 * 0.055f);
                                            let _e2058 = wing_taper;
                                            let _e2060 = aa_s;
                                            let _e2065 = wing_taper;
                                            let _e2067 = aa_s;
                                            let _e2071 = phase;
                                            back_edge = smoothstep(((0.46f + _e2058) - (_e2060 * 0.85f)), ((0.51f + _e2065) + (_e2067 * 0.85f)), _e2071);
                                            let _e2076 = aa_s;
                                            let _e2081 = aa_s;
                                            let _e2085 = phase;
                                            front_edge = (1f - smoothstep((0.84f - (_e2076 * 0.85f)), (0.89f + (_e2081 * 0.85f)), _e2085));
                                            let _e2089 = back_edge;
                                            let _e2090 = front_edge;
                                            chev_raw = (_e2089 * _e2090);
                                            let _e2095 = aa_s;
                                            far_filter = smoothstep(0.18f, 0.48f, _e2095);
                                            let _e2098 = chev_raw;
                                            let _e2100 = far_filter;
                                            chev_mask = mix(_e2098, 0.38f, _e2100);
                                            let _e2105 = aa_u;
                                            let _e2108 = aa_u;
                                            let _e2110 = au;
                                            chev_lat = (1f - smoothstep((0.74f - _e2105), (0.94f + _e2108), _e2110));
                                            let _e2114 = chev_mask;
                                            let _e2115 = chev_lat;
                                            chev = (_e2114 * _e2115);
                                            let _e2120 = phase;
                                            let _e2122 = front_edge;
                                            let _e2125 = far_filter;
                                            let _e2128 = chev_lat;
                                            lead_rim = (((smoothstep(0.68f, 0.85f, _e2120) * _e2122) * (1f - _e2125)) * _e2128);
                                            let _e2131 = lead_rim;
                                            let _e2134 = chev;
                                            let _e2138 = spine_soft;
                                            highlight = clamp((((_e2131 * 0.42f) + (_e2134 * 0.18f)) + (_e2138 * 0.1f)), 0f, 0.55f);
                                            let _e2146 = srgb_col;
                                            let _e2147 = srgb_col;
                                            let _e2156 = highlight;
                                            srgb_lit = mix(_e2146, min((_e2147 + vec3<f32>(0.18f, 0.18f, 0.16f)), vec3(1f)), vec3(_e2156));
                                            let _e2160 = srgb_lit;
                                            let _e2163 = edge_frame;
                                            srgb_lit = (_e2160 * (1f - (0.35f * _e2163)));
                                            let _e2167 = srgb_lit;
                                            lin_col = pow(max(_e2167, vec3(0f)), vec3(2.2f));
                                            let _e2175 = frame;
                                            night_k = clamp(_e2175.sky_color.w, 0f, 1f);
                                            let _e2184 = night_k;
                                            tod_gain = mix(2.15f, 0.92f, _e2184);
                                            let _e2191 = u_heat;
                                            brake_presence = mix(1f, 1.18f, smoothstep(0.45f, 0.9f, _e2191));
                                            let _e2195 = lat_ribbon;
                                            let _e2198 = spine_soft;
                                            let _e2202 = edge_frame;
                                            ribbon_a = ((_e2195 * (0.34f + (0.12f * _e2198))) + (_e2202 * 0.22f));
                                            let _e2207 = chev;
                                            chev_a = (_e2207 * 0.56f);
                                            let _e2211 = ribbon_a;
                                            let _e2212 = chev_a;
                                            let _e2214 = brake_presence;
                                            shape_a = clamp(((_e2211 + _e2212) * _e2214), 0f, 0.9f);
                                            let _e2220 = shape_a;
                                            let _e2221 = v_colour_1;
                                            a_3 = (_e2220 * _e2221.w);
                                            let _e2225 = a_3;
                                            if (_e2225 > 0.004f) {
                                                let _e2228 = lin_col;
                                                let _e2229 = draw;
                                                let _e2233 = tod_gain;
                                                let _e2235 = out_rgb(((_e2228 * _e2229.up.w) * _e2233));
                                                local_47 = _e2235;
                                            } else {
                                                local_47 = vec3(0f);
                                            }
                                            let _e2239 = local_47;
                                            encoded = _e2239;
                                            let _e2241 = encoded;
                                            let _e2242 = a_3;
                                            let _e2243 = (_e2241 * _e2242);
                                            let _e2244 = a_3;
                                            out_color = vec4<f32>(_e2243.x, _e2243.y, _e2243.z, _e2244);
                                            return;
                                        }
                                    } else {
                                        {
                                            let _e2249 = v_colour_1;
                                            c_12 = pow(_e2249.xyz, vec3(2.2f));
                                            let _e2255 = c_12;
                                            let _e2256 = draw;
                                            let _e2260 = out_rgb((_e2255 * _e2256.up.w));
                                            encoded_1 = _e2260;
                                            let _e2262 = v_colour_1;
                                            a_4 = _e2262.w;
                                            let _e2265 = encoded_1;
                                            let _e2266 = a_4;
                                            let _e2267 = (_e2265 * _e2266);
                                            let _e2268 = a_4;
                                            out_color = vec4<f32>(_e2267.x, _e2267.y, _e2267.z, _e2268);
                                            return;
                                        }
                                    }
                                }
                            }
                        } else {
                            {
                                let _e2273 = draw;
                                up_10 = normalize(_e2273.up.xyz);
                                let _e2278 = draw;
                                sun_8 = normalize(_e2278.sun.xyz);
                                let _e2283 = frame;
                                let _e2286 = v_position_1;
                                to_eye = (_e2283.eye.xyz - _e2286);
                                let _e2289 = to_eye;
                                eye_dist = length(_e2289);
                                let _e2292 = to_eye;
                                let _e2293 = eye_dist;
                                view = vec3<f32>((_e2292 / vec3(max(_e2293, 0.0001f))));
                                let _e2301 = v_normal_1;
                                let _e2302 = v_normal_1;
                                if (dot(_e2301, _e2302) > 0.00000001f) {
                                    {
                                        let _e2306 = v_normal_1;
                                        n_geom = normalize(_e2306);
                                    }
                                } else {
                                    {
                                        let _e2308 = dp1_quad;
                                        let _e2309 = dp2_quad;
                                        fn_ = cross(_e2308, _e2309);
                                        let _e2312 = fn_;
                                        let _e2313 = fn_;
                                        if (dot(_e2312, _e2313) > 0.0000000001f) {
                                            let _e2317 = fn_;
                                            local_48 = vec3<f32>(normalize(_e2317));
                                        } else {
                                            let _e2320 = up_10;
                                            local_48 = _e2320;
                                        }
                                        let _e2322 = local_48;
                                        n_geom = _e2322;
                                    }
                                }
                                let _e2323 = blend_2;
                                let _e2325 = flags;
                                let _e2330 = flags;
                                let _e2335 = n_geom;
                                let _e2336 = view;
                                if ((((_e2323 == kCoverage) || ((_e2325 & kFlagAnimFlag) != 0u)) && ((_e2330 & kFlagBillboard) == 0u)) && (dot(_e2335, _e2336) < 0f)) {
                                    {
                                        let _e2341 = n_geom;
                                        n_geom = -(_e2341);
                                    }
                                }
                                let _e2343 = frame;
                                if (_e2343.sun_color.w >= 0f) {
                                    let _e2348 = frame;
                                    local_49 = _e2348.sun_color.xyz;
                                } else {
                                    local_49 = kSunColour;
                                }
                                let _e2352 = local_49;
                                sun_col = _e2352;
                                let _e2354 = frame;
                                if (_e2354.sun_color.w >= 0f) {
                                    let _e2359 = frame;
                                    local_50 = _e2359.sky_color.xyz;
                                } else {
                                    local_50 = kSkyColour;
                                }
                                let _e2363 = local_50;
                                sky_col = _e2363;
                                let _e2365 = frame;
                                if (_e2365.sun_color.w >= 0f) {
                                    let _e2370 = frame;
                                    local_51 = _e2370.ground_color.xyz;
                                } else {
                                    local_51 = kGroundColour;
                                }
                                let _e2374 = local_51;
                                gnd_col = _e2374;
                                let _e2376 = frame;
                                if (_e2376.track_light_color.w > 0.5f) {
                                    let _e2381 = sun_col;
                                    let _e2382 = frame;
                                    sun_col = (_e2381 * _e2382.track_light_color.xyz);
                                }
                                let _e2386 = frame;
                                if (_e2386.track_dark_color.w > 0.001f) {
                                    {
                                        let _e2391 = gnd_col;
                                        let _e2392 = frame;
                                        let _e2395 = frame;
                                        gnd_col = mix(_e2391, _e2392.track_dark_color.xyz, vec3(clamp(_e2395.track_dark_color.w, 0f, 1f)));
                                    }
                                }
                                let _e2403 = frame;
                                if (_e2403.sun_color.w >= 0f) {
                                    let _e2408 = frame;
                                    local_52 = clamp(_e2408.sun_color.w, 0f, 1f);
                                } else {
                                    let _e2414 = frame;
                                    local_52 = clamp(_e2414.shadow.z, 0f, 1f);
                                }
                                let _e2421 = local_52;
                                shadow_scale = _e2421;
                                let _e2425 = flags;
                                if ((kWorldPassMode == 3i) && ((_e2425 & kFlagWater) != 0u)) {
                                    {
                                        let _e2430 = frame;
                                        t_sec = _e2430.env_basis_x.w;
                                        let _e2434 = v_uv2_1;
                                        wp = _e2434;
                                        let _e2436 = frame;
                                        t_x = normalize(_e2436.env_basis_x.xyz);
                                        let _e2441 = frame;
                                        t_z = normalize(_e2441.env_basis_z.xyz);
                                        let _e2446 = t_x;
                                        let _e2447 = n_geom;
                                        let _e2448 = t_x;
                                        let _e2449 = n_geom;
                                        t_proj = (_e2446 - (_e2447 * dot(_e2448, _e2449)));
                                        let _e2454 = t_proj;
                                        let _e2455 = t_proj;
                                        if (dot(_e2454, _e2455) > 0.0001f) {
                                            let _e2459 = t_proj;
                                            local_53 = normalize(_e2459);
                                        } else {
                                            let _e2461 = t_z;
                                            local_53 = _e2461;
                                        }
                                        let _e2463 = local_53;
                                        t_hat = _e2463;
                                        let _e2465 = n_geom;
                                        let _e2466 = t_hat;
                                        b_hat = normalize(cross(_e2465, _e2466));
                                        let _e2470 = uv0_dx_quad;
                                        let _e2472 = uv0_dy_quad;
                                        has_authored_flow_uv = ((length(_e2470) + length(_e2472)) > 0.00001f);
                                        let _e2478 = n_geom;
                                        nw = _e2478;
                                        let _e2480 = flags;
                                        if ((_e2480 & kFlagNormalMap) != 0u) {
                                            {
                                                let _e2486 = has_authored_flow_uv;
                                                if _e2486 {
                                                    {
                                                        let _e2487 = v_uv0_1;
                                                        let _e2490 = t_sec;
                                                        wuv_a = ((_e2487 * 50f) + (_e2490 * vec2<f32>(0.1f, 0.01f)));
                                                        let _e2496 = v_uv0_1;
                                                        let _e2499 = t_sec;
                                                        wuv_b = ((_e2496 * 30f) + (_e2499 * vec2<f32>(0.1f, 0.015f)));
                                                    }
                                                } else {
                                                    {
                                                        let _e2505 = wp;
                                                        let _e2508 = t_sec;
                                                        wuv_a = ((_e2505 * 0.145f) + (_e2508 * vec2<f32>(0.1f, 0.01f)));
                                                        let _e2514 = wp;
                                                        let _e2517 = t_sec;
                                                        wuv_b = ((_e2514 * 0.09f) + (_e2517 * vec2<f32>(0.1f, 0.015f)));
                                                    }
                                                }
                                                let _e2523 = wuv_a;
                                                let _e2524 = textureSample(normal_map_tex, normal_map_smp, _e2523);
                                                na = _e2524.xy;
                                                let _e2527 = flags;
                                                if ((_e2527 & kFlagWaterNormalB) != 0u) {
                                                    let _e2531 = wuv_b;
                                                    let _e2532 = textureSample(layer_b_tex, layer_b_smp, _e2531);
                                                    local_54 = _e2532.xy;
                                                } else {
                                                    let _e2534 = wuv_b;
                                                    let _e2535 = textureSample(normal_map_tex, normal_map_smp, _e2534);
                                                    local_54 = _e2535.xy;
                                                }
                                                let _e2538 = local_54;
                                                nb = _e2538;
                                                let _e2540 = nb;
                                                let _e2541 = na;
                                                let _e2542 = water_overlay(_e2540, _e2541);
                                                nm = _e2542;
                                                let _e2545 = nm;
                                                t_xy = ((2f * _e2545) - vec2(1f));
                                                let _e2552 = t_xy;
                                                let _e2553 = t_xy;
                                                t_zn = sqrt(max((1f - dot(_e2552, _e2553)), 0f));
                                                let _e2560 = t_hat;
                                                let _e2562 = t_xy;
                                                let _e2565 = b_hat;
                                                let _e2566 = t_xy;
                                                let _e2570 = n_geom;
                                                let _e2571 = t_zn;
                                                n_ts = normalize((((-(_e2560) * _e2562.x) + (_e2565 * _e2566.y)) + (_e2570 * _e2571)));
                                                let _e2576 = n_geom;
                                                let _e2577 = n_ts;
                                                nw = normalize(mix(_e2576, _e2577, vec3(0.1f)));
                                            }
                                        } else {
                                            {
                                                let _e2582 = wp;
                                                let _e2587 = t_sec;
                                                s0_ = (dot(_e2582, vec2<f32>(0.82f, 0.28f)) - (_e2587 * 1.25f));
                                                let _e2592 = wp;
                                                let _e2598 = t_sec;
                                                s1_ = (dot(_e2592, vec2<f32>(-0.44f, 1.18f)) - (_e2598 * 1.65f));
                                                let _e2604 = s0_;
                                                let _e2610 = s1_;
                                                let _e2617 = s0_;
                                                let _e2623 = s1_;
                                                grad = vec2<f32>((((0.82f * cos(_e2604)) * 0.08f) - ((0.44f * cos(_e2610)) * 0.06f)), (((0.28f * cos(_e2617)) * 0.08f) + ((1.18f * cos(_e2623)) * 0.06f)));
                                                let _e2631 = n_geom;
                                                let _e2632 = t_hat;
                                                let _e2633 = grad;
                                                let _e2636 = b_hat;
                                                let _e2637 = grad;
                                                nw = normalize((_e2631 + ((_e2632 * _e2633.x) + (_e2636 * _e2637.y))));
                                            }
                                        }
                                        let _e2645 = view;
                                        let _e2646 = nw;
                                        fresnel = clamp((0.6f * (1f - abs(dot(_e2645, _e2646)))), 0f, 1f);
                                        let _e2655 = view;
                                        let _e2657 = nw;
                                        r_dir = reflect(-(_e2655), _e2657);
                                        let _e2660 = r_dir;
                                        let _e2661 = up_10;
                                        r_up = dot(_e2660, _e2661);
                                        let _e2664 = r_up;
                                        if (_e2664 < 0.02f) {
                                            {
                                                let _e2667 = r_dir;
                                                let _e2668 = up_10;
                                                let _e2670 = r_up;
                                                r_dir = normalize((_e2667 + (_e2668 * (0.02f - _e2670))));
                                            }
                                        }
                                        let _e2675 = frame;
                                        if (_e2675.shadow_far_bias.z > 0.5f) {
                                            let _e2680 = r_dir;
                                            let _e2681 = render_to_game_dir(_e2680);
                                            let _e2683 = textureSampleLevel(environment_tex, environment_smp, _e2681, 0.25f);
                                            let _e2686 = sanitize_hdr(_e2683.xyz, 32f);
                                            local_55 = _e2686;
                                        } else {
                                            let _e2687 = r_dir;
                                            let _e2688 = up_10;
                                            let _e2689 = sun_8;
                                            let _e2690 = sky_colour(_e2687, _e2688, _e2689);
                                            let _e2692 = sanitize_hdr(_e2690, 32f);
                                            local_55 = _e2692;
                                        }
                                        let _e2694 = local_55;
                                        refl = _e2694;
                                        let _e2697 = sky_col;
                                        let _e2700 = gnd_col;
                                        amb_w = ((0.7f * _e2697) + (0.3f * _e2700));
                                        let _e2704 = amb_w;
                                        let _e2705 = sun_col;
                                        e_lit = clamp((_e2704 + _e2705), vec3(0f), vec3(1f));
                                        let _e2713 = frame;
                                        if (_e2713.mat_water_deep.w > 0.5f) {
                                            let _e2718 = frame;
                                            local_56 = _e2718.mat_water_deep.xyz;
                                        } else {
                                            local_56 = vec3<f32>(0.00121f, 0.00121f, 0.00182f);
                                        }
                                        let _e2726 = local_56;
                                        c_deep = _e2726;
                                        let _e2728 = frame;
                                        if (_e2728.mat_water_deep.w > 0.5f) {
                                            let _e2733 = frame;
                                            local_57 = _e2733.mat_water_shallow.xyz;
                                        } else {
                                            local_57 = vec3<f32>(0.04971f, 0.05448f, 0.0648f);
                                        }
                                        let _e2741 = local_57;
                                        c_shallow = _e2741;
                                        let _e2743 = c_deep;
                                        let _e2744 = c_shallow;
                                        let _e2745 = fresnel;
                                        c_body = mix(_e2743, _e2744, vec3(_e2745));
                                        let _e2749 = e_lit;
                                        let _e2750 = c_body;
                                        let _e2751 = refl;
                                        let _e2752 = fresnel;
                                        c_base = (_e2749 * (_e2750 + ((_e2751 * _e2752) * 0.9f)));
                                        let _e2762 = up_10;
                                        let _e2763 = sun_8;
                                        sun_above = smoothstep(-0.04f, 0.14f, dot(_e2762, _e2763));
                                        let _e2767 = view;
                                        let _e2768 = sun_8;
                                        let _e2769 = safe_half_vec(_e2767, _e2768);
                                        h_w = _e2769;
                                        let _e2771 = nw;
                                        let _e2772 = h_w;
                                        nh_3 = clamp(dot(_e2771, _e2772), 0f, 1f);
                                        let _e2778 = shadow_scale;
                                        if (_e2778 > 0.001f) {
                                            let _e2782 = v_position_1;
                                            let _e2783 = n_geom;
                                            let _e2784 = sun_shadow_pcf(_e2782, _e2783);
                                            let _e2785 = shadow_scale;
                                            local_58 = mix(1f, _e2784, _e2785);
                                        } else {
                                            local_58 = 1f;
                                        }
                                        let _e2789 = local_58;
                                        shade_w = _e2789;
                                        let _e2791 = sun_col;
                                        let _e2792 = nh_3;
                                        let _e2794 = safe_spec_pow_hp(_e2792, 1300f);
                                        let _e2798 = fresnel;
                                        let _e2803 = shade_w;
                                        let _e2805 = sun_above;
                                        spec_col = ((((_e2791 * f32(_e2794)) * ((0.2f * _e2798) * 8f)) * _e2803) * _e2805);
                                        let _e2808 = c_base;
                                        let _e2809 = spec_col;
                                        w_col = (_e2808 + _e2809);
                                        if kMobileFast {
                                            local_59 = 4i;
                                        } else {
                                            local_59 = 24i;
                                        }
                                        let _e2815 = local_59;
                                        hl_cap_w = _e2815;
                                        let _e2817 = headlights;
                                        let _e2823 = hl_cap_w;
                                        hl_count_w = min(i32((_e2817.count_night.x + 0.5f)), _e2823);
                                        let _e2826 = headlights;
                                        hl_night_w = _e2826.count_night.y;
                                        let _e2831 = hl_count_w;
                                        let _e2835 = hl_night_w;
                                        if kMobileFast {
                                            local_60 = 0.02f;
                                        } else {
                                            local_60 = 0.004f;
                                        }
                                        let _e2839 = local_60;
                                        let _e2843 = eye_dist;
                                        if (((!(kEnvProbe) && (_e2831 > 0i)) && (_e2835 > _e2839)) && (!(kMobileFast) || (_e2843 < 110f))) {
                                            {
                                                loop {
                                                    let _e2853 = i_5;
                                                    let _e2854 = hl_count_w;
                                                    if !((_e2853 < _e2854)) {
                                                        break;
                                                    }
                                                    {
                                                        let _e2860 = i_5;
                                                        let _e2863 = headlights.beams[_e2860];
                                                        origin_1 = _e2863.origin_range.xyz;
                                                        let _e2867 = i_5;
                                                        let _e2870 = headlights.beams[_e2867];
                                                        range_1 = _e2870.origin_range.w;
                                                        let _e2874 = v_position_1;
                                                        let _e2875 = origin_1;
                                                        to_p_1 = (_e2874 - _e2875);
                                                        let _e2878 = to_p_1;
                                                        let _e2879 = to_p_1;
                                                        d2_1 = dot(_e2878, _e2879);
                                                        let _e2882 = d2_1;
                                                        let _e2883 = range_1;
                                                        let _e2884 = range_1;
                                                        let _e2887 = d2_1;
                                                        if ((_e2882 >= (_e2883 * _e2884)) || (_e2887 < 0.04f)) {
                                                            continue;
                                                        }
                                                        let _e2891 = i_5;
                                                        let _e2894 = headlights.beams[_e2891];
                                                        bdir = _e2894.dir_power.xyz;
                                                        let _e2898 = to_p_1;
                                                        let _e2899 = bdir;
                                                        if (dot(_e2898, _e2899) <= 0.15f) {
                                                            continue;
                                                        }
                                                        let _e2903 = i_5;
                                                        let _e2906 = headlights.beams[_e2903];
                                                        let _e2908 = v_position_1;
                                                        c_13 = (_e2906.proj * vec4<f32>(_e2908.x, _e2908.y, _e2908.z, 1f));
                                                        let _e2916 = c_13;
                                                        if (_e2916.w <= 0.05f) {
                                                            continue;
                                                        }
                                                        let _e2920 = c_13;
                                                        let _e2922 = c_13;
                                                        buv_1 = (((_e2920.xy / vec2(_e2922.w)) * 0.5f) + vec2(0.5f));
                                                        let _e2932 = buv_1;
                                                        let _e2936 = buv_1;
                                                        let _e2941 = buv_1;
                                                        let _e2946 = buv_1;
                                                        if ((((_e2932.x <= 0f) || (_e2936.x >= 1f)) || (_e2941.y <= 0f)) || (_e2946.y >= 1f)) {
                                                            continue;
                                                        }
                                                        let _e2951 = buv_1;
                                                        let _e2952 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e2951);
                                                        ck_1 = _e2952;
                                                        let _e2954 = ck_1;
                                                        let _e2956 = ck_1;
                                                        let _e2959 = ck_1;
                                                        let _e2962 = ck_1;
                                                        pattern = (max(max(_e2954.x, _e2956.y), _e2959.z) * max(_e2962.w, 0.25f));
                                                        let _e2968 = d2_1;
                                                        dist_1 = sqrt(_e2968);
                                                        let _e2972 = dist_1;
                                                        let _e2973 = range_1;
                                                        att_1 = pow(clamp((1f - (_e2972 / _e2973)), 0f, 1f), 1.35f);
                                                        let _e2984 = buv_1;
                                                        let _e2990 = buv_1;
                                                        let _e2997 = buv_1;
                                                        let _e3004 = buv_1;
                                                        edge_1 = (((smoothstep(0f, 0.08f, _e2984.x) * (1f - smoothstep(0.92f, 1f, _e2990.x))) * smoothstep(0f, 0.08f, _e2997.y)) * (1f - smoothstep(0.92f, 1f, _e3004.y)));
                                                        let _e3010 = to_p_1;
                                                        let _e3012 = dist_1;
                                                        l_w = vec3<f32>((-(_e3010) / vec3(_e3012)));
                                                        let _e3017 = nw;
                                                        let _e3018 = l_w;
                                                        nl_hl_1 = max(dot(_e3017, _e3018), 0f);
                                                        let _e3026 = n_geom;
                                                        let _e3027 = l_w;
                                                        let _e3032 = nl_hl_1;
                                                        facing_1 = (smoothstep(-0.05f, 0.02f, dot(_e3026, _e3027)) * mix(0.28f, 1f, _e3032));
                                                        let _e3036 = view;
                                                        let _e3037 = l_w;
                                                        let _e3038 = safe_half_vec(_e3036, _e3037);
                                                        h_hl = _e3038;
                                                        let _e3040 = nw;
                                                        let _e3041 = h_hl;
                                                        let _e3044 = safe_spec_pow(dot(_e3040, _e3041), 48f);
                                                        spec_hl = (f32(_e3044) * 0.65f);
                                                        let _e3049 = i_5;
                                                        let _e3052 = headlights.beams[_e3049];
                                                        let _e3055 = pattern;
                                                        let _e3056 = att_1;
                                                        let _e3058 = edge_1;
                                                        let _e3060 = i_5;
                                                        let _e3063 = headlights.beams[_e3060];
                                                        beam_c = (_e3052.color.xyz * (((_e3055 * _e3056) * _e3058) * _e3063.dir_power.w));
                                                        let _e3069 = hl_w_sum;
                                                        let _e3070 = beam_c;
                                                        let _e3075 = facing_1;
                                                        let _e3077 = spec_hl;
                                                        let _e3081 = fresnel;
                                                        hl_w_sum = (_e3069 + (_e3070 * ((vec3<f32>(0.08f, 0.14f, 0.15f) * _e3075) + (vec3(_e3077) * (0.35f + (0.65f * _e3081))))));
                                                    }
                                                    continuing {
                                                        let _e2857 = i_5;
                                                        i_5 = (_e2857 + 1i);
                                                    }
                                                }
                                                let _e3088 = w_col;
                                                let _e3089 = hl_w_sum;
                                                let _e3090 = hl_night_w;
                                                w_col = (_e3088 + (_e3089 * _e3090));
                                            }
                                        }
                                        let _e3093 = w_col;
                                        let _e3094 = draw;
                                        w_col = (_e3093 * _e3094.up.w);
                                        let _e3098 = w_col;
                                        let _e3099 = v_position_1;
                                        let _e3100 = up_10;
                                        let _e3101 = sun_8;
                                        let _e3102 = apply_haze(_e3098, _e3099, _e3100, _e3101);
                                        w_col = _e3102;
                                        let _e3103 = w_col;
                                        let _e3104 = out_rgb(_e3103);
                                        w_enc = _e3104;
                                        let _e3106 = has_authored_flow_uv;
                                        let _e3108 = v_colour_1;
                                        let _e3113 = v_colour_1;
                                        let _e3118 = v_colour_1;
                                        let _e3123 = v_colour_1;
                                        is_fallback_water = ((((!(_e3106) && (_e3108.x > 0.995f)) && (_e3113.y > 0.995f)) && (_e3118.z > 0.995f)) && (_e3123.w > 0.995f));
                                        let _e3129 = is_fallback_water;
                                        if _e3129 {
                                            local_61 = 0.72f;
                                        } else {
                                            let _e3131 = v_colour_1;
                                            local_61 = clamp(_e3131.y, 0f, 1f);
                                        }
                                        let _e3137 = local_61;
                                        base_opac = _e3137;
                                        let _e3139 = base_opac;
                                        let _e3141 = fresnel;
                                        wa = clamp(mix(_e3139, 1f, _e3141), 0f, 1f);
                                        let _e3147 = blend_2;
                                        let _e3149 = wa;
                                        if ((_e3147 == kAlpha) && (_e3149 < 0.004f)) {
                                            discard;
                                        }
                                        let _e3153 = blend_2;
                                        if (_e3153 == kAlpha) {
                                            let _e3155 = w_enc;
                                            let _e3156 = wa;
                                            let _e3157 = (_e3155 * _e3156);
                                            let _e3158 = wa;
                                            local_62 = vec4<f32>(_e3157.x, _e3157.y, _e3157.z, _e3158);
                                        } else {
                                            let _e3163 = w_enc;
                                            local_62 = vec4<f32>(_e3163.x, _e3163.y, _e3163.z, 1f);
                                        }
                                        let _e3170 = local_62;
                                        out_color = _e3170;
                                        return;
                                    }
                                } else {
                                    {
                                        let _e3188 = v_uv0_1;
                                        let _e3189 = draw;
                                        uv_b_saved = (_e3188 * _e3189.tint.zw);
                                        let _e3205 = flags;
                                        if ((_e3205 & kFlagTextured) != 0u) {
                                            {
                                                let _e3216 = frame;
                                                hex_global = ((((kEnableHexTiling && (kWorldPassMode != 2i)) && !(kEnvProbe)) && !(kMobileFast)) && (_e3216.shadow_bias.z > 0.5f));
                                                let _e3223 = hex_global;
                                                let _e3224 = flags;
                                                let _e3232 = flags;
                                                if ((_e3223 && ((_e3224 & 12u) != 0u)) && ((_e3232 & 1048608u) == 0u)) {
                                                    {
                                                        let _e3242 = n_geom;
                                                        let _e3243 = up_10;
                                                        ny_w = smoothstep(0.72f, 0.84f, abs(dot(_e3242, _e3243)));
                                                        let _e3251 = eye_dist;
                                                        dist_w = (1f - smoothstep(180f, 220f, f32(_e3251)));
                                                        let _e3256 = ny_w;
                                                        let _e3257 = dist_w;
                                                        hex_blend = (_e3256 * _e3257);
                                                    }
                                                }
                                                let _e3259 = hex_blend;
                                                use_hex = (_e3259 > 0.001f);
                                                let _e3262 = v_uv0_1;
                                                let _e3263 = draw;
                                                uv_a = (_e3262 * _e3263.tint.xy);
                                                let _e3268 = hex_global;
                                                if _e3268 {
                                                    {
                                                        let _e3269 = uv0_dx_quad;
                                                        let _e3270 = draw;
                                                        uv_a_dx = (_e3269 * _e3270.tint.xy);
                                                        let _e3275 = uv0_dy_quad;
                                                        let _e3276 = draw;
                                                        uv_a_dy = (_e3275 * _e3276.tint.xy);
                                                        let _e3281 = use_hex;
                                                        if _e3281 {
                                                            {
                                                                loop {
                                                                    {
                                                                        let _e3283 = uv_a;
                                                                        let _e3286 = hex_tile_setup(_e3283, (&_bw));
                                                                        hex_a = _e3286;
                                                                        let _e3287 = hex_a;
                                                                        let _e3289 = hex_a;
                                                                        let _e3291 = uv_a_dx;
                                                                        let _e3292 = hex_rot_v(_e3289.cs1_, _e3291);
                                                                        let _e3293 = hex_a;
                                                                        let _e3295 = uv_a_dy;
                                                                        let _e3296 = hex_rot_v(_e3293.cs1_, _e3295);
                                                                        let _e3297 = textureSampleGrad(albedo_tex, albedo_smp, _e3287.uv1_, _e3292, _e3296);
                                                                        _c1_ = _e3297;
                                                                        let _e3299 = hex_a;
                                                                        let _e3301 = hex_a;
                                                                        let _e3303 = uv_a_dx;
                                                                        let _e3304 = hex_rot_v(_e3301.cs2_, _e3303);
                                                                        let _e3305 = hex_a;
                                                                        let _e3307 = uv_a_dy;
                                                                        let _e3308 = hex_rot_v(_e3305.cs2_, _e3307);
                                                                        let _e3309 = textureSampleGrad(albedo_tex, albedo_smp, _e3299.uv2_, _e3304, _e3308);
                                                                        _c2_ = _e3309;
                                                                        let _e3311 = hex_a;
                                                                        let _e3313 = hex_a;
                                                                        let _e3315 = uv_a_dx;
                                                                        let _e3316 = hex_rot_v(_e3313.cs3_, _e3315);
                                                                        let _e3317 = hex_a;
                                                                        let _e3319 = uv_a_dy;
                                                                        let _e3320 = hex_rot_v(_e3317.cs3_, _e3319);
                                                                        let _e3321 = textureSampleGrad(albedo_tex, albedo_smp, _e3311.uv3_, _e3316, _e3320);
                                                                        _c3_ = _e3321;
                                                                        let _e3323 = _c1_;
                                                                        let _e3324 = _c2_;
                                                                        let _e3325 = _c3_;
                                                                        let _e3326 = _bw;
                                                                        let _e3327 = hex_tile_weights(_e3323, _e3324, _e3325, _e3326);
                                                                        hex_w_a = _e3327;
                                                                        let _e3328 = _c1_;
                                                                        let _e3329 = hex_w_a;
                                                                        let _e3332 = _c2_;
                                                                        let _e3333 = hex_w_a;
                                                                        let _e3337 = _c3_;
                                                                        let _e3338 = hex_w_a;
                                                                        t_1 = (((_e3328 * _e3329.x) + (_e3332 * _e3333.y)) + (_e3337 * _e3338.z));
                                                                    }
                                                                    if true {
                                                                        break;
                                                                    }
                                                                }
                                                                let _e3344 = hex_blend;
                                                                if (_e3344 < 0.999f) {
                                                                    {
                                                                        let _e3347 = uv_a;
                                                                        let _e3348 = uv_a_dx;
                                                                        let _e3349 = uv_a_dy;
                                                                        let _e3350 = textureSampleGrad(albedo_tex, albedo_smp, _e3347, _e3348, _e3349);
                                                                        let _e3351 = t_1;
                                                                        let _e3352 = hex_blend;
                                                                        t_1 = mix(_e3350, _e3351, vec4(_e3352));
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e3355 = uv_a;
                                                                let _e3356 = uv_a_dx;
                                                                let _e3357 = uv_a_dy;
                                                                let _e3358 = textureSampleGrad(albedo_tex, albedo_smp, _e3355, _e3356, _e3357);
                                                                t_1 = _e3358;
                                                            }
                                                        }
                                                    }
                                                } else {
                                                    {
                                                        let _e3361 = have_early_cutout;
                                                        if ((kWorldPassMode == 2i) && _e3361) {
                                                            let _e3363 = early_cutout_t;
                                                            local_63 = _e3363;
                                                        } else {
                                                            let _e3364 = uv_a;
                                                            let _e3365 = textureSample(albedo_tex, albedo_smp, _e3364);
                                                            local_63 = _e3365;
                                                        }
                                                        let _e3367 = local_63;
                                                        t_1 = _e3367;
                                                    }
                                                }
                                                let _e3370 = flags;
                                                if ((kWorldPassMode != 2i) && ((_e3370 & 12u) != 0u)) {
                                                    {
                                                        let _e3378 = v_uv0_1;
                                                        let _e3379 = draw;
                                                        uv_b = (_e3378 * _e3379.tint.zw);
                                                        let _e3384 = uv_b;
                                                        uv_b_saved = _e3384;
                                                        let _e3386 = hex_global;
                                                        if _e3386 {
                                                            {
                                                                let _e3387 = uv0_dx_quad;
                                                                let _e3388 = draw;
                                                                uv_b_dx = (_e3387 * _e3388.tint.zw);
                                                                let _e3393 = uv0_dy_quad;
                                                                let _e3394 = draw;
                                                                uv_b_dy = (_e3393 * _e3394.tint.zw);
                                                                let _e3399 = use_hex;
                                                                if _e3399 {
                                                                    {
                                                                        loop {
                                                                            {
                                                                                let _e3401 = uv_b;
                                                                                let _e3404 = hex_tile_setup(_e3401, (&_bw_1));
                                                                                hex_b = _e3404;
                                                                                let _e3405 = hex_b;
                                                                                let _e3407 = hex_b;
                                                                                let _e3409 = uv_b_dx;
                                                                                let _e3410 = hex_rot_v(_e3407.cs1_, _e3409);
                                                                                let _e3411 = hex_b;
                                                                                let _e3413 = uv_b_dy;
                                                                                let _e3414 = hex_rot_v(_e3411.cs1_, _e3413);
                                                                                let _e3415 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3405.uv1_, _e3410, _e3414);
                                                                                _c1_1 = _e3415;
                                                                                let _e3417 = hex_b;
                                                                                let _e3419 = hex_b;
                                                                                let _e3421 = uv_b_dx;
                                                                                let _e3422 = hex_rot_v(_e3419.cs2_, _e3421);
                                                                                let _e3423 = hex_b;
                                                                                let _e3425 = uv_b_dy;
                                                                                let _e3426 = hex_rot_v(_e3423.cs2_, _e3425);
                                                                                let _e3427 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3417.uv2_, _e3422, _e3426);
                                                                                _c2_1 = _e3427;
                                                                                let _e3429 = hex_b;
                                                                                let _e3431 = hex_b;
                                                                                let _e3433 = uv_b_dx;
                                                                                let _e3434 = hex_rot_v(_e3431.cs3_, _e3433);
                                                                                let _e3435 = hex_b;
                                                                                let _e3437 = uv_b_dy;
                                                                                let _e3438 = hex_rot_v(_e3435.cs3_, _e3437);
                                                                                let _e3439 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3429.uv3_, _e3434, _e3438);
                                                                                _c3_1 = _e3439;
                                                                                let _e3441 = _c1_1;
                                                                                let _e3442 = _c2_1;
                                                                                let _e3443 = _c3_1;
                                                                                let _e3444 = _bw_1;
                                                                                let _e3445 = hex_tile_weights(_e3441, _e3442, _e3443, _e3444);
                                                                                hex_w_b = _e3445;
                                                                                let _e3446 = _c1_1;
                                                                                let _e3447 = hex_w_b;
                                                                                let _e3450 = _c2_1;
                                                                                let _e3451 = hex_w_b;
                                                                                let _e3455 = _c3_1;
                                                                                let _e3456 = hex_w_b;
                                                                                b_2 = (((_e3446 * _e3447.x) + (_e3450 * _e3451.y)) + (_e3455 * _e3456.z));
                                                                            }
                                                                            if true {
                                                                                break;
                                                                            }
                                                                        }
                                                                        let _e3462 = hex_blend;
                                                                        if (_e3462 < 0.999f) {
                                                                            {
                                                                                let _e3465 = uv_b;
                                                                                let _e3466 = uv_b_dx;
                                                                                let _e3467 = uv_b_dy;
                                                                                let _e3468 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3465, _e3466, _e3467);
                                                                                let _e3469 = b_2;
                                                                                let _e3470 = hex_blend;
                                                                                b_2 = mix(_e3468, _e3469, vec4(_e3470));
                                                                            }
                                                                        }
                                                                    }
                                                                } else {
                                                                    {
                                                                        let _e3473 = uv_b;
                                                                        let _e3474 = uv_b_dx;
                                                                        let _e3475 = uv_b_dy;
                                                                        let _e3476 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3473, _e3474, _e3475);
                                                                        b_2 = _e3476;
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e3477 = uv_b;
                                                                let _e3478 = textureSample(layer_b_tex, layer_b_smp, _e3477);
                                                                b_2 = _e3478;
                                                            }
                                                        }
                                                        let _e3479 = flags;
                                                        if ((_e3479 & kFlagSplat) != 0u) {
                                                            {
                                                                let _e3483 = v_uv1_1;
                                                                let _e3484 = textureSample(splat_map_tex, splat_map_smp, _e3483);
                                                                sp = _e3484;
                                                                let _e3486 = sp;
                                                                layer_b_w = clamp(_e3486.x, 0f, 1f);
                                                                let _e3491 = t_1;
                                                                let _e3492 = b_2;
                                                                let _e3493 = layer_b_w;
                                                                t_1 = mix(_e3491, _e3492, vec4(_e3493));
                                                                let _e3496 = flags;
                                                                if ((_e3496 & kFlagLayerC) != 0u) {
                                                                    {
                                                                        let _e3500 = draw;
                                                                        tc = unpack2x16float(bitcast<u32>(_e3500.params.w));
                                                                        let _e3506 = tc;
                                                                        if (abs(_e3506.x) < 0.0001f) {
                                                                            let _e3512 = draw;
                                                                            tc.x = _e3512.tint.z;
                                                                        }
                                                                        let _e3515 = tc;
                                                                        if (abs(_e3515.y) < 0.0001f) {
                                                                            let _e3521 = draw;
                                                                            tc.y = _e3521.tint.w;
                                                                        }
                                                                        let _e3524 = v_uv0_1;
                                                                        let _e3525 = tc;
                                                                        uv_c = (_e3524 * _e3525);
                                                                        let _e3529 = hex_global;
                                                                        if _e3529 {
                                                                            {
                                                                                let _e3530 = uv0_dx_quad;
                                                                                let _e3531 = tc;
                                                                                uv_c_dx = (_e3530 * _e3531);
                                                                                let _e3534 = uv0_dy_quad;
                                                                                let _e3535 = tc;
                                                                                uv_c_dy = (_e3534 * _e3535);
                                                                                let _e3538 = use_hex;
                                                                                if _e3538 {
                                                                                    {
                                                                                        loop {
                                                                                            {
                                                                                                loop {
                                                                                                    {
                                                                                                        let _e3542 = uv_c;
                                                                                                        let _e3545 = hex_tile_setup(_e3542, (&_bw_2));
                                                                                                        _hs = _e3545;
                                                                                                        let _e3546 = _hs;
                                                                                                        let _e3548 = _hs;
                                                                                                        let _e3550 = uv_c_dx;
                                                                                                        let _e3551 = hex_rot_v(_e3548.cs1_, _e3550);
                                                                                                        let _e3552 = _hs;
                                                                                                        let _e3554 = uv_c_dy;
                                                                                                        let _e3555 = hex_rot_v(_e3552.cs1_, _e3554);
                                                                                                        let _e3556 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3546.uv1_, _e3551, _e3555);
                                                                                                        _c1_2 = _e3556;
                                                                                                        let _e3558 = _hs;
                                                                                                        let _e3560 = _hs;
                                                                                                        let _e3562 = uv_c_dx;
                                                                                                        let _e3563 = hex_rot_v(_e3560.cs2_, _e3562);
                                                                                                        let _e3564 = _hs;
                                                                                                        let _e3566 = uv_c_dy;
                                                                                                        let _e3567 = hex_rot_v(_e3564.cs2_, _e3566);
                                                                                                        let _e3568 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3558.uv2_, _e3563, _e3567);
                                                                                                        _c2_2 = _e3568;
                                                                                                        let _e3570 = _hs;
                                                                                                        let _e3572 = _hs;
                                                                                                        let _e3574 = uv_c_dx;
                                                                                                        let _e3575 = hex_rot_v(_e3572.cs3_, _e3574);
                                                                                                        let _e3576 = _hs;
                                                                                                        let _e3578 = uv_c_dy;
                                                                                                        let _e3579 = hex_rot_v(_e3576.cs3_, _e3578);
                                                                                                        let _e3580 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3570.uv3_, _e3575, _e3579);
                                                                                                        _c3_2 = _e3580;
                                                                                                        let _e3582 = _c1_2;
                                                                                                        let _e3583 = _c2_2;
                                                                                                        let _e3584 = _c3_2;
                                                                                                        let _e3585 = _bw_2;
                                                                                                        let _e3586 = hex_tile_weights(_e3582, _e3583, _e3584, _e3585);
                                                                                                        _hw = _e3586;
                                                                                                        let _e3587 = _c1_2;
                                                                                                        let _e3588 = _hw;
                                                                                                        let _e3591 = _c2_2;
                                                                                                        let _e3592 = _hw;
                                                                                                        let _e3596 = _c3_2;
                                                                                                        let _e3597 = _hw;
                                                                                                        c_14 = (((_e3587 * _e3588.x) + (_e3591 * _e3592.y)) + (_e3596 * _e3597.z));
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
                                                                                        let _e3605 = hex_blend;
                                                                                        if (_e3605 < 0.999f) {
                                                                                            {
                                                                                                let _e3608 = uv_c;
                                                                                                let _e3609 = uv_c_dx;
                                                                                                let _e3610 = uv_c_dy;
                                                                                                let _e3611 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3608, _e3609, _e3610);
                                                                                                let _e3612 = c_14;
                                                                                                let _e3613 = hex_blend;
                                                                                                c_14 = mix(_e3611, _e3612, vec4(_e3613));
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                } else {
                                                                                    {
                                                                                        let _e3616 = uv_c;
                                                                                        let _e3617 = uv_c_dx;
                                                                                        let _e3618 = uv_c_dy;
                                                                                        let _e3619 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3616, _e3617, _e3618);
                                                                                        c_14 = _e3619;
                                                                                    }
                                                                                }
                                                                            }
                                                                        } else {
                                                                            {
                                                                                let _e3620 = uv_c;
                                                                                let _e3621 = textureSample(layer_c_tex, layer_c_smp, _e3620);
                                                                                c_14 = _e3621;
                                                                            }
                                                                        }
                                                                        let _e3622 = sp;
                                                                        let _e3624 = c_14;
                                                                        wc = clamp((_e3622.y * _e3624.w), 0f, 1f);
                                                                        let _e3631 = wc;
                                                                        layer_c_w = _e3631;
                                                                        let _e3632 = t_1;
                                                                        let _e3633 = c_14;
                                                                        let _e3634 = wc;
                                                                        t_1 = mix(_e3632, _e3633, vec4(_e3634));
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e3641 = eye_dist;
                                                                let _e3646 = flags;
                                                                let _e3651 = flags;
                                                                if (((!(kEnvProbe) && (!(kMobileFast) || (_e3641 < 50f))) && ((_e3646 & kFlagRoad) != 0u)) && ((_e3651 & kFlagRoadNoise) != 0u)) {
                                                                    {
                                                                        let _e3656 = v_uv0_1;
                                                                        let _e3659 = textureSample(splat_map_tex, splat_map_smp, (_e3656 * 0.5f));
                                                                        road_noise_luma = dot(_e3659.xyz, vec3<f32>(0.299f, 0.587f, 0.114f));
                                                                        let _e3666 = road_noise_luma;
                                                                        noise_edge = ((_e3666 - 0.5f) * 0.3f);
                                                                    }
                                                                }
                                                                let _e3671 = v_colour_1;
                                                                raw_b = clamp(_e3671.x, 0f, 1f);
                                                                let _e3679 = raw_b;
                                                                let _e3684 = raw_b;
                                                                edge_mask_b = (smoothstep(0f, 0.12f, _e3679) * (1f - smoothstep(0.88f, 1f, _e3684)));
                                                                let _e3689 = raw_b;
                                                                let _e3690 = noise_edge;
                                                                let _e3691 = edge_mask_b;
                                                                layer_b_w = clamp((_e3689 + (_e3690 * _e3691)), 0f, 1f);
                                                                let _e3697 = t_1;
                                                                let _e3698 = b_2;
                                                                let _e3699 = layer_b_w;
                                                                t_1 = mix(_e3697, _e3698, vec4(_e3699));
                                                                let _e3702 = flags;
                                                                if ((_e3702 & kFlagLayerC) != 0u) {
                                                                    {
                                                                        let _e3706 = draw;
                                                                        tc_1 = unpack2x16float(bitcast<u32>(_e3706.params.w));
                                                                        let _e3712 = tc_1;
                                                                        if (abs(_e3712.x) < 0.0001f) {
                                                                            let _e3718 = draw;
                                                                            tc_1.x = _e3718.tint.z;
                                                                        }
                                                                        let _e3721 = tc_1;
                                                                        if (abs(_e3721.y) < 0.0001f) {
                                                                            let _e3727 = draw;
                                                                            tc_1.y = _e3727.tint.w;
                                                                        }
                                                                        let _e3730 = v_uv0_1;
                                                                        let _e3731 = tc_1;
                                                                        uv_c_1 = (_e3730 * _e3731);
                                                                        let _e3735 = hex_global;
                                                                        if _e3735 {
                                                                            {
                                                                                let _e3736 = uv0_dx_quad;
                                                                                let _e3737 = tc_1;
                                                                                uv_c_dx_1 = (_e3736 * _e3737);
                                                                                let _e3740 = uv0_dy_quad;
                                                                                let _e3741 = tc_1;
                                                                                uv_c_dy_1 = (_e3740 * _e3741);
                                                                                let _e3744 = use_hex;
                                                                                if _e3744 {
                                                                                    {
                                                                                        loop {
                                                                                            {
                                                                                                loop {
                                                                                                    {
                                                                                                        let _e3748 = uv_c_1;
                                                                                                        let _e3751 = hex_tile_setup(_e3748, (&_bw_3));
                                                                                                        _hs_1 = _e3751;
                                                                                                        let _e3752 = _hs_1;
                                                                                                        let _e3754 = _hs_1;
                                                                                                        let _e3756 = uv_c_dx_1;
                                                                                                        let _e3757 = hex_rot_v(_e3754.cs1_, _e3756);
                                                                                                        let _e3758 = _hs_1;
                                                                                                        let _e3760 = uv_c_dy_1;
                                                                                                        let _e3761 = hex_rot_v(_e3758.cs1_, _e3760);
                                                                                                        let _e3762 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3752.uv1_, _e3757, _e3761);
                                                                                                        _c1_3 = _e3762;
                                                                                                        let _e3764 = _hs_1;
                                                                                                        let _e3766 = _hs_1;
                                                                                                        let _e3768 = uv_c_dx_1;
                                                                                                        let _e3769 = hex_rot_v(_e3766.cs2_, _e3768);
                                                                                                        let _e3770 = _hs_1;
                                                                                                        let _e3772 = uv_c_dy_1;
                                                                                                        let _e3773 = hex_rot_v(_e3770.cs2_, _e3772);
                                                                                                        let _e3774 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3764.uv2_, _e3769, _e3773);
                                                                                                        _c2_3 = _e3774;
                                                                                                        let _e3776 = _hs_1;
                                                                                                        let _e3778 = _hs_1;
                                                                                                        let _e3780 = uv_c_dx_1;
                                                                                                        let _e3781 = hex_rot_v(_e3778.cs3_, _e3780);
                                                                                                        let _e3782 = _hs_1;
                                                                                                        let _e3784 = uv_c_dy_1;
                                                                                                        let _e3785 = hex_rot_v(_e3782.cs3_, _e3784);
                                                                                                        let _e3786 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3776.uv3_, _e3781, _e3785);
                                                                                                        _c3_3 = _e3786;
                                                                                                        let _e3788 = _c1_3;
                                                                                                        let _e3789 = _c2_3;
                                                                                                        let _e3790 = _c3_3;
                                                                                                        let _e3791 = _bw_3;
                                                                                                        let _e3792 = hex_tile_weights(_e3788, _e3789, _e3790, _e3791);
                                                                                                        _hw_1 = _e3792;
                                                                                                        let _e3793 = _c1_3;
                                                                                                        let _e3794 = _hw_1;
                                                                                                        let _e3797 = _c2_3;
                                                                                                        let _e3798 = _hw_1;
                                                                                                        let _e3802 = _c3_3;
                                                                                                        let _e3803 = _hw_1;
                                                                                                        c_15 = (((_e3793 * _e3794.x) + (_e3797 * _e3798.y)) + (_e3802 * _e3803.z));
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
                                                                                        let _e3811 = hex_blend;
                                                                                        if (_e3811 < 0.999f) {
                                                                                            {
                                                                                                let _e3814 = uv_c_1;
                                                                                                let _e3815 = uv_c_dx_1;
                                                                                                let _e3816 = uv_c_dy_1;
                                                                                                let _e3817 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3814, _e3815, _e3816);
                                                                                                let _e3818 = c_15;
                                                                                                let _e3819 = hex_blend;
                                                                                                c_15 = mix(_e3817, _e3818, vec4(_e3819));
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                } else {
                                                                                    {
                                                                                        let _e3822 = uv_c_1;
                                                                                        let _e3823 = uv_c_dx_1;
                                                                                        let _e3824 = uv_c_dy_1;
                                                                                        let _e3825 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3822, _e3823, _e3824);
                                                                                        c_15 = _e3825;
                                                                                    }
                                                                                }
                                                                            }
                                                                        } else {
                                                                            {
                                                                                let _e3826 = uv_c_1;
                                                                                let _e3827 = textureSample(layer_c_tex, layer_c_smp, _e3826);
                                                                                c_15 = _e3827;
                                                                            }
                                                                        }
                                                                        let _e3828 = v_colour_1;
                                                                        raw_c = clamp(_e3828.y, 0f, 1f);
                                                                        let _e3836 = raw_c;
                                                                        let _e3841 = raw_c;
                                                                        edge_mask_c = (smoothstep(0f, 0.12f, _e3836) * (1f - smoothstep(0.88f, 1f, _e3841)));
                                                                        let _e3846 = raw_c;
                                                                        let _e3847 = noise_edge;
                                                                        let _e3848 = edge_mask_c;
                                                                        layer_c_w = clamp((_e3846 + (_e3847 * _e3848)), 0f, 1f);
                                                                        let _e3854 = t_1;
                                                                        let _e3855 = c_15;
                                                                        let _e3856 = layer_c_w;
                                                                        t_1 = mix(_e3854, _e3855, vec4(_e3856));
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e3863 = flags;
                                                if (((kWorldPassMode != 2i) && !(kEnvProbe)) && ((_e3863 & kFlagRoad) != 0u)) {
                                                    {
                                                        let _e3868 = flags;
                                                        let _e3873 = eye_dist;
                                                        if (((_e3868 & kFlagRoadNoise) != 0u) && (!(kMobileFast) || (_e3873 < 50f))) {
                                                            {
                                                                let _e3878 = road_noise_luma;
                                                                if (_e3878 >= 0f) {
                                                                    let _e3881 = road_noise_luma;
                                                                    local_64 = _e3881;
                                                                } else {
                                                                    let _e3882 = v_uv0_1;
                                                                    let _e3885 = textureSample(splat_map_tex, splat_map_smp, (_e3882 * 0.5f));
                                                                    local_64 = dot(_e3885.xyz, vec3<f32>(0.299f, 0.587f, 0.114f));
                                                                }
                                                                let _e3893 = local_64;
                                                                rn_spec = _e3893;
                                                                let _e3895 = road_spec_mod;
                                                                let _e3898 = rn_spec;
                                                                road_spec_mod = (_e3895 * mix(0.88f, 1.12f, _e3898));
                                                            }
                                                        }
                                                        let _e3901 = flags;
                                                        let _e3906 = eye_dist;
                                                        if (((_e3901 & kFlagRoadModulate) != 0u) && (!(kMobileFast) || (_e3906 < 85f))) {
                                                            {
                                                                let _e3911 = v_uv1_1;
                                                                let _e3912 = textureSample(spec_map_tex, spec_map_smp, _e3911);
                                                                r_mod = _e3912.xyz;
                                                                let _e3915 = t_1;
                                                                let _e3917 = t_1;
                                                                let _e3923 = r_mod;
                                                                let _e3930 = (_e3917.xyz * clamp(mix(vec3(0.82f), vec3(1.16f), _e3923), vec3(0.75f), vec3(1.22f)));
                                                                t_1.x = _e3930.x;
                                                                t_1.y = _e3930.y;
                                                                t_1.z = _e3930.z;
                                                                let _e3937 = road_spec_mod;
                                                                let _e3940 = r_mod;
                                                                road_spec_mod = (_e3937 * mix(0.86f, 1.14f, dot(_e3940, vec3(0.3333f))));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e3946 = flags;
                                                if ((_e3946 & kFlagVertexLit) != 0u) {
                                                    {
                                                        let _e3950 = v_colour_1;
                                                        vc = max(_e3950.xyz, vec3(0f));
                                                        let _e3956 = t_1;
                                                        let _e3958 = t_1;
                                                        if kMobileFast {
                                                            let _e3960 = vc;
                                                            let _e3961 = vc;
                                                            local_65 = (_e3960 * _e3961);
                                                        } else {
                                                            let _e3963 = vc;
                                                            local_65 = pow(_e3963, vec3(2.2f));
                                                        }
                                                        let _e3968 = local_65;
                                                        let _e3969 = (_e3958.xyz * _e3968);
                                                        t_1.x = _e3969.x;
                                                        t_1.y = _e3969.y;
                                                        t_1.z = _e3969.z;
                                                    }
                                                }
                                            }
                                        } else {
                                            let _e3976 = flags;
                                            if ((_e3976 & kFlagVertexLit) != 0u) {
                                                {
                                                    let _e3980 = v_colour_1;
                                                    vc_1 = max(_e3980.xyz, vec3(0f));
                                                    if kMobileFast {
                                                        let _e3986 = vc_1;
                                                        let _e3987 = vc_1;
                                                        local_66 = (_e3986 * _e3987);
                                                    } else {
                                                        let _e3989 = vc_1;
                                                        local_66 = pow(_e3989, vec3(2.2f));
                                                    }
                                                    let _e3994 = local_66;
                                                    let _e3995 = draw;
                                                    let _e3998 = (_e3994 * _e3995.tint.xyz);
                                                    let _e3999 = v_colour_1;
                                                    t_1 = vec4<f32>(_e3998.x, _e3998.y, _e3998.z, _e3999.w);
                                                }
                                            } else {
                                                {
                                                    let _e4005 = draw;
                                                    let _e4007 = _e4005.tint.xyz;
                                                    t_1 = vec4<f32>(_e4007.x, _e4007.y, _e4007.z, 1f);
                                                }
                                            }
                                        }
                                        let _e4018 = blend_2;
                                        if (((kWorldPassMode == 3i) || (kWorldPassMode == 5i)) && (_e4018 == kAdditive)) {
                                            {
                                                let _e4021 = t_1;
                                                add_col = _e4021;
                                                let _e4023 = flags;
                                                let _e4027 = flags;
                                                let _e4032 = flags;
                                                if ((((_e4023 & kFlagTextured) != 0u) && ((_e4027 & kFlagVertexBlend) != 0u)) && ((_e4032 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e4037 = frame;
                                                        t_sec_1 = _e4037.env_basis_x.w;
                                                        let _e4041 = v_uv0_1;
                                                        let _e4042 = draw;
                                                        base_uv = (_e4041 * _e4042.tint.xy);
                                                        let _e4047 = base_uv;
                                                        let _e4049 = t_sec_1;
                                                        let _e4055 = textureSample(albedo_tex, albedo_smp, (_e4047 + vec2<f32>(0f, (-(_e4049) * 0.78f))));
                                                        f1_ = _e4055;
                                                        let _e4057 = base_uv;
                                                        let _e4063 = t_sec_1;
                                                        let _e4069 = textureSample(albedo_tex, albedo_smp, ((_e4057 * vec2<f32>(1.12f, 0.92f)) + vec2<f32>(0.17f, (-(_e4063) * 1.24f))));
                                                        f2_ = _e4069;
                                                        let _e4071 = f1_;
                                                        let _e4073 = f2_;
                                                        let _e4077 = mix(_e4071.xyz, _e4073.xyz, vec3(0.42f));
                                                        let _e4078 = f1_;
                                                        let _e4080 = f2_;
                                                        add_col = vec4<f32>(_e4077.x, _e4077.y, _e4077.z, clamp(max(_e4078.w, (_e4080.w * 0.85f)), 0f, 1f));
                                                        let _e4092 = v_uv0_1;
                                                        let _e4093 = draw;
                                                        let _e4098 = t_sec_1;
                                                        let _e4104 = textureSample(layer_b_tex, layer_b_smp, ((_e4092 * _e4093.tint.zw) + vec2<f32>(0f, (-(_e4098) * 0.45f))));
                                                        op = _e4104;
                                                        let _e4107 = add_col;
                                                        let _e4109 = op;
                                                        if (_e4109.w < 0.99f) {
                                                            let _e4113 = op;
                                                            local_67 = _e4113.w;
                                                        } else {
                                                            let _e4115 = op;
                                                            local_67 = dot(_e4115.xyz, vec3(0.3333f));
                                                        }
                                                        let _e4121 = local_67;
                                                        add_col.w = (_e4107.w * clamp(_e4121, 0f, 1f));
                                                        let _e4129 = up_10;
                                                        let _e4130 = sun_8;
                                                        sun_above_a = smoothstep(-0.04f, 0.16f, dot(_e4129, _e4130));
                                                        let _e4134 = sky_col;
                                                        let _e4137 = sun_col;
                                                        let _e4139 = sun_above_a;
                                                        foam_lit = ((_e4134 * 0.78f) + (_e4137 * (0.48f * _e4139)));
                                                        let _e4144 = add_col;
                                                        let _e4146 = add_col;
                                                        let _e4148 = foam_lit;
                                                        let _e4154 = (_e4146.xyz * clamp(_e4148, vec3(0.04f), vec3(1.15f)));
                                                        add_col.x = _e4154.x;
                                                        add_col.y = _e4154.y;
                                                        add_col.z = _e4154.z;
                                                        let _e4162 = add_col;
                                                        let _e4164 = frame;
                                                        add_col.w = clamp((_e4162.w * clamp(_e4164.mat_foliage_water.w, 0f, 2.5f)), 0f, 1f);
                                                    }
                                                }
                                                let _e4174 = add_col;
                                                let _e4176 = add_col;
                                                let _e4179 = v_colour_1;
                                                let _e4182 = draw;
                                                let _e4186 = v_position_1;
                                                let _e4187 = up_10;
                                                let _e4188 = haze_transmittance(_e4186, _e4187);
                                                add_lin = ((((_e4174.xyz * _e4176.w) * _e4179.w) * _e4182.up.w) * _e4188);
                                                let _e4191 = add_lin;
                                                let _e4192 = out_rgb(_e4191);
                                                out_color = vec4<f32>(_e4192.x, _e4192.y, _e4192.z, 0f);
                                                return;
                                            }
                                        } else {
                                            {
                                                let _e4203 = blend_2;
                                                if (((kWorldPassMode == 2i) || (kWorldPassMode == 3i)) && (_e4203 == kCoverage)) {
                                                    {
                                                        let _e4208 = have_early_cutout;
                                                        if ((kWorldPassMode == 2i) && _e4208) {
                                                            {
                                                                let _e4210 = early_a2c_alpha;
                                                                a2c_alpha = _e4210;
                                                            }
                                                        } else {
                                                            {
                                                                let _e4211 = t_1;
                                                                let _e4213 = fwidth(_e4211.w);
                                                                a_fw = clamp(max(_e4213, 0.0001f), 0.015f, 0.16f);
                                                                let _e4220 = t_1;
                                                                if (_e4220.w >= 0.85f) {
                                                                    local_68 = 1f;
                                                                } else {
                                                                    let _e4225 = t_1;
                                                                    let _e4229 = a_fw;
                                                                    local_68 = clamp((((_e4225.w - 0.42f) / _e4229) + 0.5f), 0f, 1f);
                                                                }
                                                                let _e4237 = local_68;
                                                                a2c_alpha = _e4237;
                                                                let _e4238 = flags;
                                                                let _e4242 = t_1;
                                                                let _e4247 = a2c_alpha;
                                                                if ((((_e4238 & kFlagAlphaTest) != 0u) && (_e4242.w < 0.42f)) || (_e4247 <= 0.004f)) {
                                                                    discard;
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e4251 = flags;
                                                if ((_e4251 & kFlagBillboard) != 0u) {
                                                    {
                                                        let _e4255 = v_colour_1;
                                                        bvc = max(_e4255.xyz, vec3(0f));
                                                        let _e4261 = t_1;
                                                        let _e4263 = t_1;
                                                        if kMobileFast {
                                                            let _e4266 = bvc;
                                                            let _e4269 = bvc;
                                                            local_69 = (_e4266 * mix(vec3(1f), sqrt(_e4269), vec3(0.7f)));
                                                        } else {
                                                            let _e4275 = bvc;
                                                            local_69 = pow(_e4275, vec3(1.35f));
                                                        }
                                                        let _e4280 = local_69;
                                                        let _e4282 = (_e4263.xyz * (1.85f * _e4280));
                                                        t_1.x = _e4282.x;
                                                        t_1.y = _e4282.y;
                                                        t_1.z = _e4282.z;
                                                    }
                                                }
                                                let _e4289 = n_geom;
                                                n_16 = _e4289;
                                                let _e4296 = flags;
                                                let _e4301 = flags;
                                                let _e4306 = flags;
                                                let _e4314 = flags;
                                                if (((((!(kEnvProbe) && !(kMobileFast)) && ((_e4296 & kFlagNormalMap) != 0u)) && ((_e4301 & kFlagBillboard) == 0u)) && ((_e4306 & 12u) != 0u)) && ((_e4314 & kFlagRoadModulate) == 0u)) {
                                                    {
                                                        let _e4319 = flags;
                                                        let _e4326 = flags;
                                                        explicit_norm_b = (((_e4319 & 1081344u) == 0u) && ((_e4326 & kFlagWaterNormalB) != 0u));
                                                        let _e4332 = explicit_norm_b;
                                                        if _e4332 {
                                                            {
                                                                spec_slot_is_norm_b = true;
                                                            }
                                                        } else {
                                                            let _e4334 = flags;
                                                            if ((_e4334 & kFlagSpecMap) != 0u) {
                                                                {
                                                                    let _e4341 = textureSampleLevel(spec_map_tex, spec_map_smp, vec2(0.5f), 10f);
                                                                    sp_avg = _e4341;
                                                                    let _e4343 = sp_avg;
                                                                    let _e4347 = sp_avg;
                                                                    let _e4352 = sp_avg;
                                                                    let _e4360 = sp_avg;
                                                                    if ((((_e4343.z < 0.001f) && (_e4347.w > 0.995f)) && (abs((_e4352.x - 0.5f)) < 0.2f)) && (abs((_e4360.y - 0.5f)) < 0.2f)) {
                                                                        {
                                                                            spec_slot_is_norm_b = true;
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e4370 = flags;
                                                let _e4375 = flags;
                                                let _e4380 = draw;
                                                if (((!(kEnvProbe) && ((_e4370 & kFlagNormalMap) != 0u)) && ((_e4375 & kFlagBillboard) == 0u)) && (_e4380.params.z < 0.5f)) {
                                                    {
                                                        if kMobileFast {
                                                            let _e4386 = flags;
                                                            if ((_e4386 & kFlagRoad) != 0u) {
                                                                local_70 = 24f;
                                                            } else {
                                                                local_70 = 22f;
                                                            }
                                                            let _e4393 = local_70;
                                                            local_72 = _e4393;
                                                        } else {
                                                            let _e4394 = flags;
                                                            if ((_e4394 & kFlagRoad) != 0u) {
                                                                local_71 = 95f;
                                                            } else {
                                                                local_71 = 75f;
                                                            }
                                                            let _e4401 = local_71;
                                                            local_72 = _e4401;
                                                        }
                                                        let _e4403 = local_72;
                                                        nm_near = _e4403;
                                                        if kMobileFast {
                                                            let _e4405 = flags;
                                                            if ((_e4405 & kFlagRoad) != 0u) {
                                                                local_73 = 44f;
                                                            } else {
                                                                local_73 = 40f;
                                                            }
                                                            let _e4412 = local_73;
                                                            local_75 = _e4412;
                                                        } else {
                                                            let _e4413 = flags;
                                                            if ((_e4413 & kFlagRoad) != 0u) {
                                                                local_74 = 165f;
                                                            } else {
                                                                local_74 = 130f;
                                                            }
                                                            let _e4420 = local_74;
                                                            local_75 = _e4420;
                                                        }
                                                        let _e4422 = local_75;
                                                        nm_far = _e4422;
                                                        let _e4425 = nm_near;
                                                        let _e4426 = nm_far;
                                                        let _e4427 = eye_dist;
                                                        fade_nm = (1f - smoothstep(_e4425, _e4426, _e4427));
                                                        let _e4431 = fade_nm;
                                                        if (_e4431 > 0.001f) {
                                                            {
                                                                let _e4439 = frame;
                                                                hex_global_nm = (((kEnableHexTiling && (kWorldPassMode != 2i)) && !(kMobileFast)) && (_e4439.shadow_bias.z > 0.5f));
                                                                let _e4446 = v_uv0_1;
                                                                let _e4447 = draw;
                                                                nm_uv = (_e4446 * _e4447.tint.xy);
                                                                let _e4452 = dp1_quad;
                                                                nm_dp1_ = _e4452;
                                                                let _e4454 = dp2_quad;
                                                                nm_dp2_ = _e4454;
                                                                let _e4456 = uv0_dx_quad;
                                                                let _e4457 = draw;
                                                                nm_dx = (_e4456 * _e4457.tint.xy);
                                                                let _e4462 = uv0_dy_quad;
                                                                let _e4463 = draw;
                                                                nm_dy = (_e4462 * _e4463.tint.xy);
                                                                let _e4469 = hex_global_nm;
                                                                if _e4469 {
                                                                    {
                                                                        let _e4470 = use_hex;
                                                                        if _e4470 {
                                                                            {
                                                                                loop {
                                                                                    {
                                                                                        let _e4471 = hex_a;
                                                                                        let _e4473 = hex_a;
                                                                                        let _e4475 = hex_a;
                                                                                        let _e4477 = nm_dx;
                                                                                        let _e4478 = hex_rot_v(_e4475.cs1_, _e4477);
                                                                                        let _e4479 = hex_a;
                                                                                        let _e4481 = nm_dy;
                                                                                        let _e4482 = hex_rot_v(_e4479.cs1_, _e4481);
                                                                                        let _e4483 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4473.uv1_, _e4478, _e4482);
                                                                                        let _e4490 = hex_rot_t(_e4471.cs1_, ((_e4483.xy * 2f) - vec2(1f)));
                                                                                        _n1_ = _e4490;
                                                                                        let _e4492 = hex_a;
                                                                                        let _e4494 = hex_a;
                                                                                        let _e4496 = hex_a;
                                                                                        let _e4498 = nm_dx;
                                                                                        let _e4499 = hex_rot_v(_e4496.cs2_, _e4498);
                                                                                        let _e4500 = hex_a;
                                                                                        let _e4502 = nm_dy;
                                                                                        let _e4503 = hex_rot_v(_e4500.cs2_, _e4502);
                                                                                        let _e4504 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4494.uv2_, _e4499, _e4503);
                                                                                        let _e4511 = hex_rot_t(_e4492.cs2_, ((_e4504.xy * 2f) - vec2(1f)));
                                                                                        _n2_ = _e4511;
                                                                                        let _e4513 = hex_a;
                                                                                        let _e4515 = hex_a;
                                                                                        let _e4517 = hex_a;
                                                                                        let _e4519 = nm_dx;
                                                                                        let _e4520 = hex_rot_v(_e4517.cs3_, _e4519);
                                                                                        let _e4521 = hex_a;
                                                                                        let _e4523 = nm_dy;
                                                                                        let _e4524 = hex_rot_v(_e4521.cs3_, _e4523);
                                                                                        let _e4525 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4515.uv3_, _e4520, _e4524);
                                                                                        let _e4532 = hex_rot_t(_e4513.cs3_, ((_e4525.xy * 2f) - vec2(1f)));
                                                                                        _n3_ = _e4532;
                                                                                        let _e4534 = _n1_;
                                                                                        let _e4535 = hex_w_a;
                                                                                        let _e4538 = _n2_;
                                                                                        let _e4539 = hex_w_a;
                                                                                        let _e4543 = _n3_;
                                                                                        let _e4544 = hex_w_a;
                                                                                        nm_dxy = (((_e4534 * _e4535.x) + (_e4538 * _e4539.y)) + (_e4543 * _e4544.z));
                                                                                    }
                                                                                    if true {
                                                                                        break;
                                                                                    }
                                                                                }
                                                                                let _e4550 = hex_blend;
                                                                                if (_e4550 < 0.999f) {
                                                                                    {
                                                                                        let _e4553 = nm_uv;
                                                                                        let _e4554 = nm_dx;
                                                                                        let _e4555 = nm_dy;
                                                                                        let _e4556 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4553, _e4554, _e4555);
                                                                                        let _e4563 = nm_dxy;
                                                                                        let _e4564 = hex_blend;
                                                                                        nm_dxy = mix(((_e4556.xy * 2f) - vec2(1f)), _e4563, vec2(_e4564));
                                                                                    }
                                                                                }
                                                                            }
                                                                        } else {
                                                                            {
                                                                                let _e4567 = nm_uv;
                                                                                let _e4568 = nm_dx;
                                                                                let _e4569 = nm_dy;
                                                                                let _e4570 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4567, _e4568, _e4569);
                                                                                nm_dxy = ((_e4570.xy * 2f) - vec2(1f));
                                                                            }
                                                                        }
                                                                    }
                                                                } else {
                                                                    {
                                                                        let _e4577 = nm_uv;
                                                                        let _e4578 = nm_dx;
                                                                        let _e4579 = nm_dy;
                                                                        let _e4580 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4577, _e4578, _e4579);
                                                                        nm_dxy = ((_e4580.xy * 2f) - vec2(1f));
                                                                    }
                                                                }
                                                                let _e4587 = n_geom;
                                                                let _e4588 = nm_dp1_;
                                                                let _e4589 = nm_dp2_;
                                                                let _e4590 = nm_dx;
                                                                let _e4591 = nm_dy;
                                                                let _e4592 = nm_dxy;
                                                                let _e4593 = perturb_normal_dxy_dp_duv(_e4587, _e4588, _e4589, _e4590, _e4591, _e4592);
                                                                np = _e4593;
                                                                let _e4597 = spec_slot_is_norm_b;
                                                                let _e4598 = layer_b_w;
                                                                if (_e4597 && (_e4598 > 0.01f)) {
                                                                    {
                                                                        let _e4602 = uv0_dx_quad;
                                                                        let _e4603 = draw;
                                                                        sb_dx = (_e4602 * _e4603.tint.zw);
                                                                        let _e4608 = uv0_dy_quad;
                                                                        let _e4609 = draw;
                                                                        sb_dy = (_e4608 * _e4609.tint.zw);
                                                                        let _e4615 = hex_global_nm;
                                                                        let _e4616 = use_hex;
                                                                        if (_e4615 && _e4616) {
                                                                            {
                                                                                loop {
                                                                                    {
                                                                                        let _e4618 = hex_b;
                                                                                        let _e4620 = hex_b;
                                                                                        let _e4622 = hex_b;
                                                                                        let _e4624 = sb_dx;
                                                                                        let _e4625 = hex_rot_v(_e4622.cs1_, _e4624);
                                                                                        let _e4626 = hex_b;
                                                                                        let _e4628 = sb_dy;
                                                                                        let _e4629 = hex_rot_v(_e4626.cs1_, _e4628);
                                                                                        let _e4630 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4620.uv1_, _e4625, _e4629);
                                                                                        let _e4637 = hex_rot_t(_e4618.cs1_, ((_e4630.xy * 2f) - vec2(1f)));
                                                                                        _n1_1 = _e4637;
                                                                                        let _e4639 = hex_b;
                                                                                        let _e4641 = hex_b;
                                                                                        let _e4643 = hex_b;
                                                                                        let _e4645 = sb_dx;
                                                                                        let _e4646 = hex_rot_v(_e4643.cs2_, _e4645);
                                                                                        let _e4647 = hex_b;
                                                                                        let _e4649 = sb_dy;
                                                                                        let _e4650 = hex_rot_v(_e4647.cs2_, _e4649);
                                                                                        let _e4651 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4641.uv2_, _e4646, _e4650);
                                                                                        let _e4658 = hex_rot_t(_e4639.cs2_, ((_e4651.xy * 2f) - vec2(1f)));
                                                                                        _n2_1 = _e4658;
                                                                                        let _e4660 = hex_b;
                                                                                        let _e4662 = hex_b;
                                                                                        let _e4664 = hex_b;
                                                                                        let _e4666 = sb_dx;
                                                                                        let _e4667 = hex_rot_v(_e4664.cs3_, _e4666);
                                                                                        let _e4668 = hex_b;
                                                                                        let _e4670 = sb_dy;
                                                                                        let _e4671 = hex_rot_v(_e4668.cs3_, _e4670);
                                                                                        let _e4672 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4662.uv3_, _e4667, _e4671);
                                                                                        let _e4679 = hex_rot_t(_e4660.cs3_, ((_e4672.xy * 2f) - vec2(1f)));
                                                                                        _n3_1 = _e4679;
                                                                                        let _e4681 = _n1_1;
                                                                                        let _e4682 = hex_w_b;
                                                                                        let _e4685 = _n2_1;
                                                                                        let _e4686 = hex_w_b;
                                                                                        let _e4690 = _n3_1;
                                                                                        let _e4691 = hex_w_b;
                                                                                        nm_b_dxy = (((_e4681 * _e4682.x) + (_e4685 * _e4686.y)) + (_e4690 * _e4691.z));
                                                                                    }
                                                                                    if true {
                                                                                        break;
                                                                                    }
                                                                                }
                                                                                let _e4697 = hex_blend;
                                                                                if (_e4697 < 0.999f) {
                                                                                    {
                                                                                        let _e4700 = uv_b_saved;
                                                                                        let _e4701 = sb_dx;
                                                                                        let _e4702 = sb_dy;
                                                                                        let _e4703 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4700, _e4701, _e4702);
                                                                                        let _e4710 = nm_b_dxy;
                                                                                        let _e4711 = hex_blend;
                                                                                        nm_b_dxy = mix(((_e4703.xy * 2f) - vec2(1f)), _e4710, vec2(_e4711));
                                                                                    }
                                                                                }
                                                                            }
                                                                        } else {
                                                                            {
                                                                                let _e4714 = uv_b_saved;
                                                                                let _e4715 = sb_dx;
                                                                                let _e4716 = sb_dy;
                                                                                let _e4717 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4714, _e4715, _e4716);
                                                                                nm_b_dxy = ((_e4717.xy * 2f) - vec2(1f));
                                                                            }
                                                                        }
                                                                        let _e4724 = n_geom;
                                                                        let _e4725 = dp1_quad;
                                                                        let _e4726 = dp2_quad;
                                                                        let _e4727 = sb_dx;
                                                                        let _e4728 = sb_dy;
                                                                        let _e4729 = nm_b_dxy;
                                                                        let _e4730 = perturb_normal_dxy_dp_duv(_e4724, _e4725, _e4726, _e4727, _e4728, _e4729);
                                                                        np_b = _e4730;
                                                                        let _e4732 = np;
                                                                        np_h0_ = _e4732;
                                                                        let _e4734 = np_b;
                                                                        np_h1_ = _e4734;
                                                                        let _e4736 = np_h0_;
                                                                        let _e4737 = np_h1_;
                                                                        let _e4738 = layer_b_w;
                                                                        np_m = mix(_e4736, _e4737, vec3(_e4738));
                                                                        let _e4742 = np_m;
                                                                        let _e4743 = np_m;
                                                                        np_l2_ = dot(_e4742, _e4743);
                                                                        let _e4746 = np_l2_;
                                                                        if (_e4746 > 0.000001f) {
                                                                            let _e4749 = np_m;
                                                                            let _e4750 = np_l2_;
                                                                            local_76 = vec3<f32>((_e4749 * inverseSqrt(_e4750)));
                                                                        } else {
                                                                            let _e4754 = n_geom;
                                                                            local_76 = _e4754;
                                                                        }
                                                                        let _e4756 = local_76;
                                                                        np = _e4756;
                                                                    }
                                                                }
                                                                let _e4757 = spec_slot_is_norm_b;
                                                                let _e4759 = flags;
                                                                let _e4764 = layer_b_w;
                                                                let _e4767 = layer_c_w;
                                                                if ((!(_e4757) && ((_e4759 & kFlagRoad) != 0u)) && ((_e4764 > 0.01f) || (_e4767 > 0.01f))) {
                                                                    {
                                                                        let _e4772 = nm_strength;
                                                                        let _e4775 = layer_b_w;
                                                                        let _e4779 = layer_c_w;
                                                                        nm_strength = (_e4772 * (mix(1f, 0.58f, _e4775) * mix(1f, 0.45f, _e4779)));
                                                                    }
                                                                }
                                                                let _e4783 = n_geom;
                                                                n_h0_ = _e4783;
                                                                let _e4785 = np;
                                                                n_h1_ = _e4785;
                                                                let _e4787 = n_h0_;
                                                                let _e4788 = n_h1_;
                                                                let _e4789 = fade_nm;
                                                                let _e4790 = nm_strength;
                                                                n_m = mix(_e4787, _e4788, vec3((_e4789 * _e4790)));
                                                                let _e4795 = n_m;
                                                                let _e4796 = n_m;
                                                                n_l2_ = dot(_e4795, _e4796);
                                                                let _e4799 = n_l2_;
                                                                if (_e4799 > 0.000001f) {
                                                                    let _e4802 = n_m;
                                                                    let _e4803 = n_l2_;
                                                                    local_77 = vec3<f32>((_e4802 * inverseSqrt(_e4803)));
                                                                } else {
                                                                    let _e4807 = n_geom;
                                                                    local_77 = _e4807;
                                                                }
                                                                let _e4809 = local_77;
                                                                n_16 = _e4809;
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e4813 = flags;
                                                let _e4818 = spec_slot_is_norm_b;
                                                let _e4821 = flags;
                                                let _e4826 = flags;
                                                let _e4834 = flags;
                                                let _e4842 = flags;
                                                let _e4847 = eye_dist;
                                                has_real_spec = (((((!(kEnvProbe) && ((_e4813 & kFlagSpecMap) != 0u)) && !(_e4818)) && ((_e4821 & kFlagBillboard) == 0u)) && !(((kMobileFast && ((_e4826 & 12u) != 0u)) && ((_e4834 & kFlagNormalMap) != 0u)))) && ((!(kMobileFast) || ((_e4842 & kFlagRoad) != 0u)) || (_e4847 < 48f)));
                                                let _e4853 = has_real_spec;
                                                if _e4853 {
                                                    {
                                                        let _e4854 = v_uv0_1;
                                                        let _e4855 = draw;
                                                        sp_uv = (_e4854 * _e4855.tint.xy);
                                                        let _e4860 = uv0_dx_quad;
                                                        let _e4861 = draw;
                                                        sp_dx = (_e4860 * _e4861.tint.xy);
                                                        let _e4866 = uv0_dy_quad;
                                                        let _e4867 = draw;
                                                        sp_dy = (_e4866 * _e4867.tint.xy);
                                                        let _e4875 = frame;
                                                        let _e4881 = use_hex;
                                                        if (((kEnableHexTiling && !(kMobileFast)) && (_e4875.shadow_bias.z > 0.5f)) && _e4881) {
                                                            {
                                                                loop {
                                                                    {
                                                                        let _e4883 = hex_a;
                                                                        let _e4885 = hex_a;
                                                                        let _e4887 = sp_dx;
                                                                        let _e4888 = hex_rot_v(_e4885.cs1_, _e4887);
                                                                        let _e4889 = hex_a;
                                                                        let _e4891 = sp_dy;
                                                                        let _e4892 = hex_rot_v(_e4889.cs1_, _e4891);
                                                                        let _e4893 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4883.uv1_, _e4888, _e4892);
                                                                        _s1_ = _e4893;
                                                                        let _e4895 = hex_a;
                                                                        let _e4897 = hex_a;
                                                                        let _e4899 = sp_dx;
                                                                        let _e4900 = hex_rot_v(_e4897.cs2_, _e4899);
                                                                        let _e4901 = hex_a;
                                                                        let _e4903 = sp_dy;
                                                                        let _e4904 = hex_rot_v(_e4901.cs2_, _e4903);
                                                                        let _e4905 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4895.uv2_, _e4900, _e4904);
                                                                        _s2_ = _e4905;
                                                                        let _e4907 = hex_a;
                                                                        let _e4909 = hex_a;
                                                                        let _e4911 = sp_dx;
                                                                        let _e4912 = hex_rot_v(_e4909.cs3_, _e4911);
                                                                        let _e4913 = hex_a;
                                                                        let _e4915 = sp_dy;
                                                                        let _e4916 = hex_rot_v(_e4913.cs3_, _e4915);
                                                                        let _e4917 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4907.uv3_, _e4912, _e4916);
                                                                        _s3_ = _e4917;
                                                                        let _e4919 = _s1_;
                                                                        let _e4920 = hex_w_a;
                                                                        let _e4923 = _s2_;
                                                                        let _e4924 = hex_w_a;
                                                                        let _e4928 = _s3_;
                                                                        let _e4929 = hex_w_a;
                                                                        sp_sample = (((_e4919 * _e4920.x) + (_e4923 * _e4924.y)) + (_e4928 * _e4929.z));
                                                                    }
                                                                    if true {
                                                                        break;
                                                                    }
                                                                }
                                                                let _e4935 = hex_blend;
                                                                if (_e4935 < 0.999f) {
                                                                    {
                                                                        let _e4938 = sp_uv;
                                                                        let _e4939 = sp_dx;
                                                                        let _e4940 = sp_dy;
                                                                        let _e4941 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4938, _e4939, _e4940);
                                                                        let _e4942 = sp_sample;
                                                                        let _e4943 = hex_blend;
                                                                        sp_sample = mix(_e4941, _e4942, vec4(_e4943));
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e4946 = sp_uv;
                                                                let _e4947 = sp_dx;
                                                                let _e4948 = sp_dy;
                                                                let _e4949 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4946, _e4947, _e4948);
                                                                sp_sample = _e4949;
                                                            }
                                                        }
                                                        let _e4950 = sp_sample;
                                                        spec_mask = dot(_e4950.xyz, vec3(0.3333f));
                                                    }
                                                }
                                                let _e4961 = flags;
                                                if ((_e4961 & 1097776u) == 0u) {
                                                    {
                                                        let _e4974 = draw;
                                                        lmp = unpack2x16float(bitcast<u32>(_e4974.params.w));
                                                        let _e4980 = lmp;
                                                        let _e4985 = lmp;
                                                        if ((_e4980.y < -0.01f) && (_e4985.y >= -4.5f)) {
                                                            {
                                                                let _e4991 = lmp;
                                                                refl_strength = -(_e4991.y);
                                                                let _e4994 = flags;
                                                                let _e4998 = lmp;
                                                                let _e5003 = lmp;
                                                                if ((((_e4994 & kFlagLightMap) != 0u) && (_e4998.x > 0.01f)) && (_e5003.x <= 6f)) {
                                                                    let _e5008 = lmp;
                                                                    lm_scale = _e5008.x;
                                                                }
                                                            }
                                                        } else {
                                                            let _e5010 = flags;
                                                            let _e5014 = lmp;
                                                            let _e5019 = lmp;
                                                            if ((((_e5010 & kFlagLightMap) != 0u) && (_e5014.x > 0.01f)) && (_e5019.x <= 6f)) {
                                                                {
                                                                    let _e5024 = lmp;
                                                                    lm_scale = _e5024.x;
                                                                    let _e5026 = lmp;
                                                                    let _e5030 = lmp;
                                                                    if ((_e5026.y >= 0f) && (_e5030.y <= 0.5f)) {
                                                                        let _e5035 = lmp;
                                                                        ao_floor = _e5035.y;
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e5039 = flags;
                                                let _e5043 = flags;
                                                if (((_e5039 & kFlagAoMap) != 0u) && ((_e5043 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e5048 = ao_floor;
                                                        let _e5050 = ao_floor;
                                                        let _e5052 = v_uv2_1;
                                                        let _e5053 = textureSample(ao_map_tex, ao_map_smp, _e5052);
                                                        ao = (_e5048 + ((1f - _e5050) * _e5053.y));
                                                    }
                                                }
                                                let _e5057 = n_16;
                                                let _e5058 = sun_8;
                                                ndl = max(dot(_e5057, _e5058), 0f);
                                                let _e5065 = flags;
                                                is_bb_shadow = ((_e5065 & kFlagBillboard) != 0u);
                                                let _e5070 = flags;
                                                let _e5074 = flags;
                                                is_flag_cloth = (((_e5070 & kFlagAnimFlag) != 0u) && ((_e5074 & kFlagGrass) == 0u));
                                                let _e5080 = is_bb_shadow;
                                                let _e5081 = flags;
                                                is_fol_soft = (_e5080 || ((_e5081 & kFlagAnimFlag) != 0u));
                                                let _e5089 = frame;
                                                if ((kMobileFast && !(kThreeCascades)) && (_e5089.shadow.w <= 1.5f)) {
                                                    local_78 = 240f;
                                                } else {
                                                    local_78 = 420f;
                                                }
                                                let _e5098 = local_78;
                                                sh_dist_lim = _e5098;
                                                let _e5100 = shadow_scale;
                                                let _e5103 = is_bb_shadow;
                                                let _e5104 = ndl;
                                                let _e5111 = eye_dist;
                                                let _e5112 = sh_dist_lim;
                                                if (((_e5100 > 0.001f) && (_e5103 || (_e5104 > 0f))) && ((!(kMobileFast) || kThreeCascades) || (_e5111 < _e5112))) {
                                                    {
                                                        let _e5116 = is_flag_cloth;
                                                        if _e5116 {
                                                            let _e5117 = v_position_1;
                                                            let _e5118 = up_10;
                                                            let _e5122 = sun_8;
                                                            local_79 = ((_e5117 + (_e5118 * 0.35f)) + (_e5122 * 0.25f));
                                                        } else {
                                                            let _e5126 = v_position_1;
                                                            local_79 = _e5126;
                                                        }
                                                        let _e5128 = local_79;
                                                        sh_pos = _e5128;
                                                        let _e5130 = sh_pos;
                                                        let _e5131 = is_bb_shadow;
                                                        let _e5132 = is_flag_cloth;
                                                        if (_e5131 || _e5132) {
                                                            let _e5134 = up_10;
                                                            local_80 = _e5134;
                                                        } else {
                                                            let _e5135 = n_geom;
                                                            local_80 = _e5135;
                                                        }
                                                        let _e5137 = local_80;
                                                        let _e5138 = is_bb_shadow;
                                                        let _e5140 = is_flag_cloth;
                                                        let _e5143 = blend_2;
                                                        let _e5148 = blend_2;
                                                        let _e5151 = is_bb_shadow;
                                                        let _e5153 = is_flag_cloth;
                                                        let _e5155 = eye_dist;
                                                        let _e5160 = sun_shadow(_e5130, _e5137, ((!(_e5138) && !(_e5140)) && (_e5143 != kCoverage)), (((((kWorldPassMode == 2i) || (_e5148 == kCoverage)) || _e5151) || _e5153) || (kMobileFast && (_e5155 > 24f))));
                                                        s_val = _e5160;
                                                        let _e5162 = is_flag_cloth;
                                                        if _e5162 {
                                                            let _e5165 = s_val;
                                                            local_82 = mix(0.62f, 1f, _e5165);
                                                        } else {
                                                            let _e5167 = is_fol_soft;
                                                            if _e5167 {
                                                                let _e5170 = s_val;
                                                                local_81 = mix(0.38f, 1f, _e5170);
                                                            } else {
                                                                let _e5172 = s_val;
                                                                local_81 = _e5172;
                                                            }
                                                            let _e5174 = local_81;
                                                            local_82 = _e5174;
                                                        }
                                                        let _e5176 = local_82;
                                                        raw_shade = _e5176;
                                                    }
                                                }
                                                let _e5178 = raw_shade;
                                                let _e5179 = shadow_scale;
                                                shade = mix(1f, _e5178, _e5179);
                                                let _e5182 = frame;
                                                if (_e5182.sun_color.w >= 0f) {
                                                    let _e5187 = frame;
                                                    local_83 = max(_e5187.car_light_top.w, 0.01f);
                                                } else {
                                                    local_83 = 1f;
                                                }
                                                let _e5194 = local_83;
                                                ibl_amb = _e5194;
                                                let _e5196 = flags;
                                                let _e5205 = flags;
                                                is_prop_pix = (((_e5196 & 896u) != 0u) && ((_e5205 & kFlagBillboard) == 0u));
                                                let _e5211 = is_fol_soft;
                                                let _e5212 = flags;
                                                let _e5217 = is_flag_cloth;
                                                is_veg_pix = ((_e5211 || ((_e5212 & kFlagGrass) != 0u)) && !(_e5217));
                                                let _e5221 = frame;
                                                if (_e5221.ground_color.w >= -0.5f) {
                                                    local_84 = 1f;
                                                } else {
                                                    local_84 = 0f;
                                                }
                                                let _e5230 = local_84;
                                                let _e5234 = up_10;
                                                let _e5235 = sun_8;
                                                let _e5240 = frame;
                                                day_bounce = ((_e5230 * smoothstep(-0.02f, 0.18f, dot(_e5234, _e5235))) * (1f - clamp(_e5240.sky_color.w, 0f, 1f)));
                                                let _e5249 = is_veg_pix;
                                                if _e5249 {
                                                    local_86 = 1.38f;
                                                } else {
                                                    let _e5251 = is_prop_pix;
                                                    if _e5251 {
                                                        local_85 = 1.28f;
                                                    } else {
                                                        local_85 = 1.22f;
                                                    }
                                                    let _e5255 = local_85;
                                                    local_86 = _e5255;
                                                }
                                                let _e5257 = local_86;
                                                amb_day_gain = _e5257;
                                                let _e5259 = is_prop_pix;
                                                let _e5260 = is_veg_pix;
                                                if (_e5259 || _e5260) {
                                                    let _e5263 = sky_col;
                                                    let _e5266 = gnd_col;
                                                    local_87 = ((0.72f * _e5263) + (0.28f * _e5266));
                                                } else {
                                                    let _e5269 = gnd_col;
                                                    let _e5270 = sky_col;
                                                    let _e5273 = n_16;
                                                    let _e5274 = up_10;
                                                    local_87 = mix(_e5269, _e5270, vec3((0.5f + (0.5f * dot(_e5273, _e5274)))));
                                                }
                                                let _e5281 = local_87;
                                                let _e5283 = amb_day_gain;
                                                let _e5284 = day_bounce;
                                                hemi_amb = (_e5281 * mix(1f, _e5283, _e5284));
                                                let _e5288 = draw;
                                                let _e5291 = draw;
                                                emissive_force = clamp(((_e5288.params.z - floor((_e5291.params.z + 0.01f))) / 0.45f), 0f, 1f);
                                                let _e5304 = flags;
                                                has_lm = ((_e5304 & kFlagLightMap) != 0u);
                                                let _e5309 = flags;
                                                has_em = ((_e5309 & kFlagEmissiveMap) != 0u);
                                                let _e5317 = has_lm;
                                                if _e5317 {
                                                    {
                                                        let _e5318 = frame;
                                                        let _e5321 = emissive_force;
                                                        lm_gain = max(_e5318.sky_color.w, _e5321);
                                                        let _e5324 = lm_gain;
                                                        if (_e5324 > 0.002f) {
                                                            {
                                                                let _e5327 = v_uv2_1;
                                                                let _e5328 = sample_light_map_clamp(_e5327);
                                                                let _e5330 = lm_gain;
                                                                let _e5331 = lm_scale;
                                                                lm_irrad = (_e5328.xyz * (_e5330 * _e5331));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e5334 = blend_2;
                                                let _e5336 = flags;
                                                let _e5346 = flags;
                                                is_terrain_or_road = (((_e5334 == kOpaque) && ((_e5336 & 1048588u) != 0u)) && ((_e5346 & 229424u) == 0u));
                                                let _e5361 = is_terrain_or_road;
                                                let _e5362 = v_colour_1;
                                                if (_e5361 && (_e5362.w < 0.995f)) {
                                                    let _e5367 = v_colour_1;
                                                    let _e5369 = v_colour_1;
                                                    local_88 = (_e5367.w * _e5369.w);
                                                } else {
                                                    local_88 = 1f;
                                                }
                                                let _e5374 = local_88;
                                                vcol_a_dark = _e5374;
                                                let _e5376 = t_1;
                                                let _e5378 = vcol_a_dark;
                                                albedo_shaded = (_e5376.xyz * _e5378);
                                                let _e5381 = is_prop_pix;
                                                let _e5383 = is_fol_soft;
                                                let _e5386 = shadow_scale;
                                                if ((!(_e5381) && !(_e5383)) && (_e5386 > 0.001f)) {
                                                    let _e5391 = shade;
                                                    let _e5393 = shadow_scale;
                                                    let _e5395 = shadow_ambient_tint(((1f - _e5391) * _e5393));
                                                    local_89 = _e5395;
                                                } else {
                                                    local_89 = vec3(1f);
                                                }
                                                let _e5399 = local_89;
                                                sh_amb_mod = _e5399;
                                                let _e5401 = is_veg_pix;
                                                if _e5401 {
                                                    let _e5402 = ndl;
                                                    let _e5403 = n_16;
                                                    let _e5404 = sun_8;
                                                    local_90 = mix(_e5402, clamp(((dot(_e5403, _e5404) * 0.55f) + 0.45f), 0f, 1f), 0.65f);
                                                } else {
                                                    let _e5415 = ndl;
                                                    local_90 = _e5415;
                                                }
                                                let _e5417 = local_90;
                                                ndl_eff = _e5417;
                                                let _e5419 = sun_col;
                                                let _e5422 = day_bounce;
                                                let _e5425 = ndl_eff;
                                                let _e5427 = shade;
                                                let _e5429 = hemi_amb;
                                                let _e5430 = sh_amb_mod;
                                                let _e5433 = ao;
                                                let _e5435 = lm_irrad;
                                                light = ((((((_e5419 * mix(1f, 1.18f, _e5422)) * _e5425) * _e5427) + (_e5429 * _e5430)) * _e5433) + _e5435);
                                                let _e5438 = albedo_shaded;
                                                let _e5439 = light;
                                                let _e5441 = draw;
                                                colour_4 = ((_e5438 * _e5439) * _e5441.up.w);
                                                let _e5446 = flags;
                                                is_tree_foliage = ((_e5446 & 393216u) == 393216u);
                                                let _e5456 = flags;
                                                let _e5463 = is_tree_foliage;
                                                is_foliage_sss = (((_e5456 & 262176u) != 0u) || _e5463);
                                                let _e5466 = is_foliage_sss;
                                                if _e5466 {
                                                    {
                                                        let _e5467 = up_10;
                                                        let _e5468 = sun_8;
                                                        sun_elev_fol = clamp(dot(_e5467, _e5468), 0f, 1f);
                                                        let _e5476 = sun_elev_fol;
                                                        sss_vis = smoothstep(0.02f, 0.22f, _e5476);
                                                        let _e5479 = sss_vis;
                                                        if (_e5479 > 0.001f) {
                                                            {
                                                                let _e5482 = view;
                                                                let _e5483 = sun_8;
                                                                bs_d = clamp(dot(_e5482, -(_e5483)), 0f, 1f);
                                                                if kMobileFast {
                                                                    let _e5490 = bs_d;
                                                                    let _e5491 = bs_d;
                                                                    local_91 = (_e5490 * _e5491);
                                                                } else {
                                                                    let _e5493 = bs_d;
                                                                    local_91 = pow(_e5493, 1.8f);
                                                                }
                                                                let _e5497 = local_91;
                                                                back_scatter = _e5497;
                                                                let _e5499 = n_16;
                                                                let _e5501 = sun_8;
                                                                rim_wrap = clamp(((dot(-(_e5499), _e5501) * 0.5f) + 0.5f), 0f, 1f);
                                                                let _e5511 = flags;
                                                                if ((_e5511 & kFlagBillboard) != 0u) {
                                                                    local_92 = 0.92f;
                                                                } else {
                                                                    local_92 = 1.02f;
                                                                }
                                                                let _e5518 = local_92;
                                                                let _e5519 = sss_vis;
                                                                sss_gain = (_e5518 * _e5519);
                                                                let _e5522 = t_1;
                                                                let _e5528 = frame;
                                                                let _e5533 = sun_col;
                                                                let _e5535 = back_scatter;
                                                                let _e5538 = rim_wrap;
                                                                let _e5545 = shade;
                                                                let _e5548 = sss_gain;
                                                                let _e5550 = ao;
                                                                fol_sss = ((((((_e5522.xyz * (vec3<f32>(1.28f, 1.1f, 0.76f) * _e5528.mat_foliage_water.xyz)) * _e5533) * ((_e5535 * 0.58f) + (_e5538 * 0.42f))) * mix(0.6f, 1f, _e5545)) * _e5548) * _e5550);
                                                                let _e5553 = colour_4;
                                                                let _e5554 = fol_sss;
                                                                let _e5555 = draw;
                                                                colour_4 = (_e5553 + (_e5554 * _e5555.up.w));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e5568 = flags;
                                                let _e5573 = flags;
                                                is_road_pix = (((kWorldPassMode != 2i) && ((_e5568 & kFlagRoad) != 0u)) && ((_e5573 & kFlagBillboard) == 0u));
                                                let _e5579 = is_road_pix;
                                                if _e5579 {
                                                    {
                                                        let _e5581 = t_1;
                                                        inv_b = (1f / max(_e5581.z, 0.02f));
                                                        let _e5587 = t_1;
                                                        let _e5589 = inv_b;
                                                        rb_ratio = (_e5587.x * _e5589);
                                                        let _e5592 = t_1;
                                                        let _e5594 = inv_b;
                                                        gb_ratio = (_e5592.y * _e5594);
                                                        let _e5597 = t_1;
                                                        let _e5599 = t_1;
                                                        rg_ratio = (_e5597.x / max(_e5599.y, 0.02f));
                                                        let _e5607 = rb_ratio;
                                                        let _e5611 = gb_ratio;
                                                        let _e5617 = rg_ratio;
                                                        ochre_mask = ((smoothstep(1.3f, 1.85f, _e5607) * smoothstep(1.1f, 1.42f, _e5611)) * (1f - smoothstep(1.75f, 2.35f, _e5617)));
                                                        let _e5622 = has_real_spec;
                                                        if _e5622 {
                                                            let _e5623 = ochre_mask;
                                                            local_93 = (_e5623 * 0.78f);
                                                        } else {
                                                            let _e5626 = ochre_mask;
                                                            local_93 = _e5626;
                                                        }
                                                        let _e5628 = local_93;
                                                        dirt_road = _e5628;
                                                        let _e5632 = dirt_road;
                                                        road_asphalt_w = (1f - (0.86f * _e5632));
                                                        let _e5638 = layer_b_w;
                                                        let _e5642 = layer_c_w;
                                                        let _e5645 = road_asphalt_w;
                                                        road_layer_spec = ((mix(1f, 0.4f, _e5638) * mix(1f, 0.26f, _e5642)) * _e5645);
                                                        let _e5649 = layer_b_w;
                                                        let _e5653 = layer_c_w;
                                                        let _e5658 = dirt_road;
                                                        road_layer_gloss = ((mix(1f, 0.34f, _e5649) * mix(1f, 0.22f, _e5653)) * mix(1f, 0.25f, _e5658));
                                                        if kEnableSsr {
                                                            let _e5663 = spec_mask;
                                                            let _e5666 = road_spec_mod;
                                                            let _e5668 = road_layer_spec;
                                                            surf_gloss = clamp((((0.18f + (0.24f * _e5663)) * _e5666) * _e5668), 0.02f, 0.44f);
                                                        }
                                                        let _e5676 = up_10;
                                                        let _e5677 = sun_8;
                                                        let _e5681 = frame;
                                                        road_day = (smoothstep(-0.04f, 0.16f, dot(_e5676, _e5677)) * (1f - clamp(_e5681.sky_color.w, 0f, 1f)));
                                                        let _e5690 = road_day;
                                                        if (_e5690 > 0.001f) {
                                                            {
                                                                let _e5693 = n_16;
                                                                let _e5694 = view;
                                                                nv_road = clamp(dot(_e5693, _e5694), 0f, 1f);
                                                                let _e5700 = view;
                                                                let _e5702 = n_16;
                                                                road_refl_dir = reflect(-(_e5700), _e5702);
                                                                let _e5705 = road_refl_dir;
                                                                let _e5706 = sun_8;
                                                                rs_dot = max(dot(_e5705, _e5706), 0f);
                                                                let _e5711 = rs_dot;
                                                                let _e5712 = rs_dot;
                                                                rs2_ = (_e5711 * _e5712);
                                                                if kMobileFast {
                                                                    let _e5715 = rs2_;
                                                                    let _e5716 = rs2_;
                                                                    local_94 = (_e5715 * _e5716);
                                                                } else {
                                                                    let _e5718 = rs_dot;
                                                                    local_94 = pow(_e5718, 4.5f);
                                                                }
                                                                let _e5722 = local_94;
                                                                road_sun_align = _e5722;
                                                                let _e5724 = gnd_col;
                                                                let _e5725 = sky_col;
                                                                let _e5729 = ibl_amb;
                                                                let _e5733 = frame;
                                                                let _e5739 = frame;
                                                                let _e5744 = sun_col;
                                                                let _e5748 = road_sun_align;
                                                                road_env_col = mix((((mix(_e5724, _e5725, vec3(0.58f)) * _e5729) * 1.05f) + (_e5733.fog_color.xyz * 0.2f)), max((_e5739.fog_scatter.xyz * 1.35f), (_e5744 * 0.85f)), vec3(_e5748));
                                                                let _e5753 = nv_road;
                                                                omv_rd = (1f - _e5753);
                                                                let _e5756 = omv_rd;
                                                                let _e5757 = omv_rd;
                                                                omv_rd2_ = (_e5756 * _e5757);
                                                                let _e5762 = omv_rd2_;
                                                                let _e5763 = omv_rd2_;
                                                                let _e5767 = road_layer_spec;
                                                                let _e5769 = road_spec_mod;
                                                                let _e5773 = shade;
                                                                let _e5776 = ao;
                                                                let _e5778 = road_day;
                                                                road_env_fres = ((((((0.02f + (0.13f * (_e5762 * _e5763))) * _e5767) * _e5769) * mix(0.2f, 1f, _e5773)) * _e5776) * _e5778);
                                                                let _e5781 = colour_4;
                                                                let _e5782 = road_env_col;
                                                                let _e5783 = road_env_fres;
                                                                let _e5785 = draw;
                                                                colour_4 = (_e5781 + ((_e5782 * _e5783) * _e5785.up.w));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e5794 = refl_strength;
                                                let _e5798 = flags;
                                                if (((kWorldPassMode != 2i) && (_e5794 > 0.01f)) && ((_e5798 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e5805 = spec_mask;
                                                        refl_mask = mix(0.75f, 1f, sqrt(clamp(_e5805, 0f, 1f)));
                                                        let _e5811 = is_road_pix;
                                                        if (kEnableSsr && !(_e5811)) {
                                                            let _e5816 = refl_mask;
                                                            surf_gloss = clamp((0.32f + (0.36f * _e5816)), 0.3f, 0.68f);
                                                        }
                                                        let _e5822 = n_16;
                                                        let _e5823 = view;
                                                        nv_r = clamp(dot(_e5822, _e5823), 0f, 1f);
                                                        let _e5829 = view;
                                                        let _e5831 = n_16;
                                                        r_dir_1 = reflect(-(_e5829), _e5831);
                                                        let _e5834 = r_dir_1;
                                                        let _e5835 = up_10;
                                                        r_up_1 = dot(_e5834, _e5835);
                                                        let _e5838 = r_up_1;
                                                        if (_e5838 < 0.04f) {
                                                            let _e5841 = r_dir_1;
                                                            let _e5842 = up_10;
                                                            let _e5844 = r_up_1;
                                                            r_dir_1 = normalize((_e5841 + (_e5842 * (0.04f - _e5844))));
                                                        }
                                                        let _e5851 = refl_strength;
                                                        refl_mip = mix(2.5f, 1.2f, clamp((_e5851 * 0.45f), 0f, 1f));
                                                        let _e5859 = frame;
                                                        let _e5865 = eye_dist;
                                                        if ((_e5859.shadow_far_bias.z > 0.5f) && (!(kMobileFast) || (_e5865 < 120f))) {
                                                            let _e5870 = r_dir_1;
                                                            let _e5871 = render_to_game_dir(_e5870);
                                                            let _e5872 = refl_mip;
                                                            let _e5873 = textureSampleLevel(environment_tex, environment_smp, _e5871, _e5872);
                                                            let _e5876 = sanitize_hdr(_e5873.xyz, 32f);
                                                            local_95 = _e5876;
                                                        } else {
                                                            let _e5877 = gnd_col;
                                                            let _e5878 = sky_col;
                                                            let _e5882 = r_dir_1;
                                                            let _e5883 = up_10;
                                                            let _e5888 = ibl_amb;
                                                            local_95 = (mix(_e5877, _e5878, vec3(smoothstep(-0.08f, 0.35f, dot(_e5882, _e5883)))) * _e5888);
                                                        }
                                                        let _e5891 = local_95;
                                                        env_refl = _e5891;
                                                        let _e5893 = n_16;
                                                        let _e5894 = up_10;
                                                        up_fac = clamp(((dot(_e5893, _e5894) * 0.5f) + 0.5f), 0f, 1f);
                                                        let _e5904 = gnd_col;
                                                        let _e5905 = sky_col;
                                                        let _e5908 = up_fac;
                                                        let _e5913 = ibl_amb;
                                                        bounce_floor = ((mix(_e5904, _e5905, vec3((0.25f + (0.55f * _e5908)))) * _e5913) * 0.72f);
                                                        let _e5918 = env_refl;
                                                        let _e5919 = bounce_floor;
                                                        env_refl = max(_e5918, _e5919);
                                                        let _e5922 = nv_r;
                                                        omv_r = (1f - _e5922);
                                                        let _e5927 = omv_r;
                                                        let _e5928 = omv_r;
                                                        let _e5930 = omv_r;
                                                        let _e5934 = refl_mask;
                                                        let _e5936 = refl_strength;
                                                        fres_refl = (((0.15f + (0.65f * ((_e5927 * _e5928) * _e5930))) * _e5934) * clamp((_e5936 * 0.42f), 0.18f, 0.88f));
                                                        let _e5944 = hemi_amb;
                                                        let _e5947 = up_fac;
                                                        let _e5951 = refl_mask;
                                                        satin_sheen = ((_e5944 * (0.07f + (0.08f * _e5947))) * _e5951);
                                                        let _e5954 = colour_4;
                                                        let _e5955 = env_refl;
                                                        let _e5956 = fres_refl;
                                                        let _e5960 = shade;
                                                        let _e5963 = satin_sheen;
                                                        let _e5965 = ao;
                                                        let _e5967 = draw;
                                                        colour_4 = (_e5954 + (((((_e5955 * _e5956) * mix(0.62f, 1f, _e5960)) + _e5963) * _e5965) * _e5967.up.w));
                                                    }
                                                }
                                                let _e5972 = ndl;
                                                let _e5975 = flags;
                                                if ((_e5972 > 0f) && ((_e5975 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e5980 = n_16;
                                                        n_hp = _e5980;
                                                        let _e5982 = view;
                                                        v_hp = _e5982;
                                                        let _e5984 = sun_8;
                                                        s_hp = _e5984;
                                                        let _e5986 = v_hp;
                                                        let _e5987 = s_hp;
                                                        let _e5988 = safe_half_vec(_e5986, _e5987);
                                                        h_v = _e5988;
                                                        let _e5990 = n_hp;
                                                        let _e5991 = v_hp;
                                                        nv_s = clamp(dot(_e5990, _e5991), 0f, 1f);
                                                        let _e5998 = nv_s;
                                                        omv_s = (1f - _e5998);
                                                        let _e6001 = omv_s;
                                                        let _e6002 = omv_s;
                                                        omv_s2_ = (_e6001 * _e6002);
                                                        let _e6005 = is_road_pix;
                                                        if _e6005 {
                                                            {
                                                                let _e6006 = frame;
                                                                if (_e6006.track_road_rotor.x > 0.01f) {
                                                                    let _e6011 = frame;
                                                                    local_96 = _e6011.track_road_rotor.x;
                                                                } else {
                                                                    local_96 = 0.6f;
                                                                }
                                                                let _e6016 = local_96;
                                                                road_spec_scale = _e6016;
                                                                let _e6018 = frame;
                                                                if (_e6018.track_road_rotor.y >= 4f) {
                                                                    let _e6023 = frame;
                                                                    local_97 = _e6023.track_road_rotor.y;
                                                                } else {
                                                                    local_97 = 24f;
                                                                }
                                                                let _e6028 = local_97;
                                                                road_gloss = _e6028;
                                                                let _e6030 = flags;
                                                                if ((_e6030 & 16400u) == 0u) {
                                                                    {
                                                                        let _e6037 = draw;
                                                                        rp = unpack2x16float(bitcast<u32>(_e6037.params.w));
                                                                        let _e6043 = rp;
                                                                        let _e6047 = rp;
                                                                        let _e6052 = rp;
                                                                        let _e6057 = rp;
                                                                        if ((((_e6043.x > 0.01f) && (_e6047.x <= 4f)) && (_e6052.y >= 4f)) && (_e6057.y <= 256f)) {
                                                                            {
                                                                                let _e6062 = rp;
                                                                                road_spec_scale = _e6062.x;
                                                                                let _e6064 = rp;
                                                                                road_gloss = _e6064.y;
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                                let _e6066 = road_spec_scale;
                                                                let _e6067 = frame;
                                                                road_spec_scale = (_e6066 * clamp(_e6067.track_road_rotor.z, 0.1f, 3f));
                                                                if kMobileFast {
                                                                    local_98 = 48f;
                                                                } else {
                                                                    local_98 = 96f;
                                                                }
                                                                let _e6077 = local_98;
                                                                let _e6079 = eye_dist;
                                                                aa_gloss_cap = mix(_e6077, 18f, clamp((_e6079 / 90f), 0f, 1f));
                                                                let _e6087 = road_gloss;
                                                                let _e6088 = road_layer_gloss;
                                                                let _e6092 = aa_gloss_cap;
                                                                eff_gloss = min(max((_e6087 * _e6088), 6f), _e6092);
                                                                if kMobileFast {
                                                                    let _e6097 = omv_s2_;
                                                                    let _e6098 = omv_s2_;
                                                                    local_99 = (_e6097 * _e6098);
                                                                } else {
                                                                    let _e6100 = omv_s;
                                                                    local_99 = pow(_e6100, 3.5f);
                                                                }
                                                                let _e6104 = local_99;
                                                                fres_r = (0.05f + (0.42f * _e6104));
                                                                let _e6108 = n_hp;
                                                                let _e6109 = h_v;
                                                                nh_r = clamp(dot(_e6108, _e6109), 0f, 1f);
                                                                let _e6115 = nh_r;
                                                                let _e6116 = nh_r;
                                                                nh_r2_ = (_e6115 * _e6116);
                                                                let _e6121 = ndl;
                                                                let _e6125 = ndl;
                                                                road_sun_vis = (smoothstep(0f, 0.14f, _e6121) * mix(0.55f, 1f, _e6125));
                                                                if kMobileFast {
                                                                    let _e6129 = nh_r2_;
                                                                    let _e6130 = nh_r2_;
                                                                    local_100 = (_e6129 * _e6130);
                                                                } else {
                                                                    let _e6132 = nh_r;
                                                                    let _e6133 = eff_gloss;
                                                                    let _e6138 = safe_spec_pow(_e6132, max((_e6133 * 0.18f), 3.5f));
                                                                    local_100 = _e6138;
                                                                }
                                                                let _e6140 = local_100;
                                                                broad_spec = _e6140;
                                                                let _e6142 = nh_r;
                                                                let _e6143 = eff_gloss;
                                                                let _e6144 = safe_spec_pow(_e6142, _e6143);
                                                                let _e6147 = broad_spec;
                                                                let _e6151 = road_spec_scale;
                                                                let _e6155 = road_layer_spec;
                                                                let _e6157 = fres_r;
                                                                let _e6159 = spec_mask;
                                                                let _e6161 = road_spec_mod;
                                                                let _e6163 = road_sun_vis;
                                                                let _e6165 = shade;
                                                                spec_r = (((((((((_e6144 * 0.68f) + (_e6147 * 0.26f)) * (_e6151 / 0.72f)) * _e6155) * _e6157) * _e6159) * _e6161) * _e6163) * _e6165);
                                                                let _e6168 = spec_r;
                                                                if kMobileFast {
                                                                    local_101 = 1.15f;
                                                                } else {
                                                                    local_101 = 2.2f;
                                                                }
                                                                let _e6172 = local_101;
                                                                spec_r = min(_e6168, _e6172);
                                                                let _e6174 = colour_4;
                                                                let _e6175 = sun_col;
                                                                let _e6176 = spec_r;
                                                                let _e6179 = draw;
                                                                colour_4 = (_e6174 + ((_e6175 * f32(_e6176)) * _e6179.up.w));
                                                            }
                                                        } else {
                                                            let _e6186 = refl_strength;
                                                            if ((kWorldPassMode != 2i) && (_e6186 > 0.01f)) {
                                                                {
                                                                    let _e6190 = n_hp;
                                                                    let _e6191 = h_v;
                                                                    nh_g = clamp(dot(_e6190, _e6191), 0f, 1f);
                                                                    let _e6199 = omv_s2_;
                                                                    let _e6200 = omv_s;
                                                                    fres_g = (0.14f + (0.48f * (_e6199 * _e6200)));
                                                                    let _e6205 = nh_g;
                                                                    let _e6207 = safe_spec_pow(_e6205, 6.5f);
                                                                    let _e6210 = nh_g;
                                                                    let _e6212 = safe_spec_pow(_e6210, 36f);
                                                                    let _e6216 = fres_g;
                                                                    let _e6218 = refl_mask;
                                                                    let _e6220 = ndl;
                                                                    let _e6222 = shade;
                                                                    spec_g = ((((((_e6207 * 0.42f) + (_e6212 * 0.48f)) * _e6216) * _e6218) * _e6220) * _e6222);
                                                                    let _e6225 = colour_4;
                                                                    let _e6226 = sun_col;
                                                                    let _e6227 = spec_g;
                                                                    let _e6230 = draw;
                                                                    colour_4 = (_e6225 + ((_e6226 * f32(_e6227)) * _e6230.up.w));
                                                                }
                                                            } else {
                                                                let _e6235 = has_real_spec;
                                                                if _e6235 {
                                                                    {
                                                                        let _e6237 = t_1;
                                                                        inv_bt = (1f / max(_e6237.z, 0.02f));
                                                                        let _e6245 = t_1;
                                                                        let _e6247 = inv_bt;
                                                                        let _e6252 = t_1;
                                                                        let _e6254 = inv_bt;
                                                                        let _e6261 = t_1;
                                                                        let _e6263 = t_1;
                                                                        ochre_t = ((smoothstep(1.3f, 1.85f, (_e6245.x * _e6247)) * smoothstep(1.1f, 1.42f, (_e6252.y * _e6254))) * (1f - smoothstep(1.75f, 2.35f, (_e6261.x / max(_e6263.y, 0.02f)))));
                                                                        let _e6274 = ochre_t;
                                                                        matte_soil = mix(1f, 0.52f, _e6274);
                                                                        let _e6279 = layer_b_w;
                                                                        let _e6283 = layer_c_w;
                                                                        let _e6286 = matte_soil;
                                                                        terrain_layer_spec = ((mix(1f, 0.5f, _e6279) * mix(1f, 0.36f, _e6283)) * _e6286);
                                                                        let _e6291 = layer_b_w;
                                                                        let _e6294 = layer_c_w;
                                                                        let _e6304 = ochre_t;
                                                                        terrain_layer_gloss = (mix(14f, 8f, clamp(((_e6291 * 0.72f) + (_e6294 * 0.88f)), 0f, 1f)) * mix(1f, 0.45f, _e6304));
                                                                        if kEnableSsr {
                                                                            let _e6310 = spec_mask;
                                                                            let _e6313 = terrain_layer_spec;
                                                                            surf_gloss = clamp(((0.05f + (0.08f * _e6310)) * _e6313), 0f, 0.13f);
                                                                        }
                                                                        let _e6320 = omv_s2_;
                                                                        let _e6321 = omv_s2_;
                                                                        fres = (0.03f + (0.12f * (_e6320 * _e6321)));
                                                                        let _e6326 = n_hp;
                                                                        let _e6327 = h_v;
                                                                        let _e6329 = terrain_layer_gloss;
                                                                        let _e6330 = safe_spec_pow(dot(_e6326, _e6327), _e6329);
                                                                        let _e6331 = fres;
                                                                        let _e6333 = spec_mask;
                                                                        let _e6335 = terrain_layer_spec;
                                                                        let _e6337 = ndl;
                                                                        let _e6339 = shade;
                                                                        spec = ((((((_e6330 * _e6331) * _e6333) * _e6335) * _e6337) * _e6339) * 0.22f);
                                                                        let _e6344 = colour_4;
                                                                        let _e6345 = sun_col;
                                                                        let _e6346 = spec;
                                                                        let _e6349 = draw;
                                                                        colour_4 = (_e6344 + ((_e6345 * f32(_e6346)) * _e6349.up.w));
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                if kMobileFast {
                                                    if (kWorldPassMode == 2i) {
                                                        local_102 = 2i;
                                                    } else {
                                                        local_102 = 4i;
                                                    }
                                                    let _e6359 = local_102;
                                                    local_103 = _e6359;
                                                } else {
                                                    local_103 = 24i;
                                                }
                                                let _e6362 = local_103;
                                                hl_cap = _e6362;
                                                let _e6364 = headlights;
                                                let _e6370 = hl_cap;
                                                hl_count = min(i32((_e6364.count_night.x + 0.5f)), _e6370);
                                                let _e6373 = headlights;
                                                hl_night = _e6373.count_night.y;
                                                if (kWorldPassMode == 2i) {
                                                    local_104 = 42f;
                                                } else {
                                                    local_104 = 75f;
                                                }
                                                let _e6382 = local_104;
                                                hl_max_dist = _e6382;
                                                let _e6387 = hl_count;
                                                let _e6391 = hl_night;
                                                if kMobileFast {
                                                    local_105 = 0.02f;
                                                } else {
                                                    local_105 = 0.004f;
                                                }
                                                let _e6395 = local_105;
                                                let _e6399 = eye_dist;
                                                let _e6400 = hl_max_dist;
                                                let _e6402 = flags;
                                                if ((((!(kEnvProbe) && !(kWorldDayOnly)) && (_e6387 > 0i)) && (_e6391 > _e6395)) && (!(kMobileFast) || ((_e6399 < _e6400) && ((_e6402 & kFlagBillboard) == 0u)))) {
                                                    {
                                                        loop {
                                                            let _e6414 = i_6;
                                                            let _e6415 = hl_count;
                                                            if !((_e6414 < _e6415)) {
                                                                break;
                                                            }
                                                            {
                                                                let _e6421 = i_6;
                                                                let _e6424 = headlights.beams[_e6421];
                                                                origin_2 = _e6424.origin_range.xyz;
                                                                let _e6428 = i_6;
                                                                let _e6431 = headlights.beams[_e6428];
                                                                range_2 = _e6431.origin_range.w;
                                                                let _e6435 = v_position_1;
                                                                let _e6436 = origin_2;
                                                                to_p_2 = (_e6435 - _e6436);
                                                                let _e6439 = to_p_2;
                                                                let _e6440 = to_p_2;
                                                                d2_2 = dot(_e6439, _e6440);
                                                                let _e6443 = d2_2;
                                                                let _e6444 = range_2;
                                                                let _e6445 = range_2;
                                                                let _e6448 = d2_2;
                                                                if ((_e6443 >= (_e6444 * _e6445)) || (_e6448 < 0.04f)) {
                                                                    continue;
                                                                }
                                                                let _e6452 = i_6;
                                                                let _e6455 = headlights.beams[_e6452];
                                                                bdir_1 = _e6455.dir_power.xyz;
                                                                let _e6459 = to_p_2;
                                                                let _e6460 = bdir_1;
                                                                fwd_dot = dot(_e6459, _e6460);
                                                                let _e6463 = fwd_dot;
                                                                if (_e6463 <= 0.15f) {
                                                                    continue;
                                                                }
                                                                let _e6466 = i_6;
                                                                let _e6469 = headlights.beams[_e6466];
                                                                let _e6471 = v_position_1;
                                                                c_16 = (_e6469.proj * vec4<f32>(_e6471.x, _e6471.y, _e6471.z, 1f));
                                                                let _e6479 = c_16;
                                                                if (_e6479.w <= 0.05f) {
                                                                    continue;
                                                                }
                                                                let _e6483 = c_16;
                                                                let _e6485 = c_16;
                                                                buv_2 = (((_e6483.xy / vec2(_e6485.w)) * 0.5f) + vec2(0.5f));
                                                                let _e6495 = buv_2;
                                                                let _e6499 = buv_2;
                                                                let _e6504 = buv_2;
                                                                let _e6509 = buv_2;
                                                                if ((((_e6495.x <= 0f) || (_e6499.x >= 1f)) || (_e6504.y <= 0f)) || (_e6509.y >= 1f)) {
                                                                    continue;
                                                                }
                                                                let _e6514 = buv_2;
                                                                let _e6515 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e6514);
                                                                ck_2 = _e6515;
                                                                let _e6517 = ck_2;
                                                                let _e6519 = ck_2;
                                                                let _e6522 = ck_2;
                                                                let _e6525 = ck_2;
                                                                pattern_1 = (max(max(_e6517.x, _e6519.y), _e6522.z) * max(_e6525.w, 0.25f));
                                                                let _e6531 = d2_2;
                                                                dist_2 = sqrt(_e6531);
                                                                let _e6535 = dist_2;
                                                                let _e6536 = range_2;
                                                                att_u_1 = clamp(f32((1f - (_e6535 / _e6536))), 0f, 1f);
                                                                if kMobileFast {
                                                                    let _e6544 = att_u_1;
                                                                    let _e6545 = att_u_1;
                                                                    local_106 = (_e6544 * sqrt(_e6545));
                                                                } else {
                                                                    let _e6548 = att_u_1;
                                                                    local_106 = pow(_e6548, 1.42f);
                                                                }
                                                                let _e6552 = local_106;
                                                                att_2 = _e6552;
                                                                let _e6556 = buv_2;
                                                                let _e6562 = buv_2;
                                                                let _e6569 = buv_2;
                                                                let _e6576 = buv_2;
                                                                edge_2 = (((smoothstep(0f, 0.16f, _e6556.x) * (1f - smoothstep(0.84f, 1f, _e6562.x))) * smoothstep(0f, 0.14f, _e6569.y)) * (1f - smoothstep(0.86f, 1f, _e6576.y)));
                                                                let _e6582 = n_16;
                                                                let _e6583 = to_p_2;
                                                                let _e6585 = dist_2;
                                                                nl_hl_2 = dot(_e6582, vec3<f32>((-(_e6583) / vec3(_e6585))));
                                                                let _e6594 = nl_hl_2;
                                                                let _e6598 = nl_hl_2;
                                                                facing_2 = (smoothstep(-0.05f, 0.04f, _e6594) * mix(0.32f, 1f, clamp(_e6598, 0f, 1f)));
                                                                let _e6605 = hl_sum;
                                                                let _e6606 = i_6;
                                                                let _e6609 = headlights.beams[_e6606];
                                                                let _e6617 = pattern_1;
                                                                let _e6619 = att_2;
                                                                let _e6621 = edge_2;
                                                                let _e6623 = facing_2;
                                                                let _e6625 = i_6;
                                                                let _e6628 = headlights.beams[_e6625];
                                                                hl_sum = (_e6605 + ((((((_e6609.color.xyz * vec3<f32>(1f, 0.98f, 0.94f)) * _e6617) * _e6619) * _e6621) * _e6623) * _e6628.dir_power.w));
                                                            }
                                                            continuing {
                                                                let _e6418 = i_6;
                                                                i_6 = (_e6418 + 1i);
                                                            }
                                                        }
                                                        let _e6633 = hl_sum;
                                                        let _e6636 = hl_sum;
                                                        hl_sum = (_e6633 / (vec3(1f) + (_e6636 * 0.14f)));
                                                        let _e6641 = is_road_pix;
                                                        if _e6641 {
                                                            let _e6642 = hl_sum;
                                                            let _e6644 = road_layer_spec;
                                                            let _e6646 = road_spec_mod;
                                                            let _e6648 = spec_mask;
                                                            local_107 = (_e6642 * (((0.12f * _e6644) * _e6646) * max(_e6648, 0.35f)));
                                                        } else {
                                                            local_107 = vec3(0f);
                                                        }
                                                        let _e6656 = local_107;
                                                        hl_road_spec = _e6656;
                                                        let _e6658 = colour_4;
                                                        let _e6659 = albedo_shaded;
                                                        let _e6660 = hl_sum;
                                                        let _e6662 = hl_road_spec;
                                                        let _e6664 = hl_night;
                                                        let _e6666 = draw;
                                                        colour_4 = (_e6658 + ((((_e6659 * _e6660) + _e6662) * _e6664) * _e6666.up.w));
                                                    }
                                                }
                                                if kMobileFast {
                                                    local_108 = 2i;
                                                } else {
                                                    local_108 = 6i;
                                                }
                                                let _e6674 = local_108;
                                                dyn_cap = _e6674;
                                                let _e6676 = frame;
                                                let _e6683 = dyn_cap;
                                                dyn_count = clamp(i32((_e6676.dyn_light_meta.x + 0.5f)), 0i, _e6683);
                                                let _e6689 = dyn_count;
                                                let _e6693 = flags;
                                                if (((!(kEnvProbe) && !(kWorldDayOnly)) && (_e6689 > 0i)) && ((_e6693 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e6704 = is_road_pix;
                                                        if _e6704 {
                                                            local_109 = 24f;
                                                        } else {
                                                            local_109 = 14f;
                                                        }
                                                        let _e6708 = local_109;
                                                        w_spec_pow = _e6708;
                                                        let _e6710 = is_road_pix;
                                                        if _e6710 {
                                                            let _e6712 = road_layer_spec;
                                                            let _e6714 = road_spec_mod;
                                                            let _e6716 = spec_mask;
                                                            local_112 = (((0.28f * _e6712) * _e6714) * _e6716);
                                                        } else {
                                                            let _e6718 = refl_strength;
                                                            if (_e6718 > 0.01f) {
                                                                let _e6722 = refl_mask;
                                                                local_111 = (0.35f * _e6722);
                                                            } else {
                                                                let _e6724 = has_real_spec;
                                                                if _e6724 {
                                                                    let _e6726 = spec_mask;
                                                                    local_110 = (0.12f * _e6726);
                                                                } else {
                                                                    local_110 = 0f;
                                                                }
                                                                let _e6730 = local_110;
                                                                local_111 = _e6730;
                                                            }
                                                            let _e6732 = local_111;
                                                            local_112 = _e6732;
                                                        }
                                                        let _e6734 = local_112;
                                                        w_spec_gain = _e6734;
                                                        let _e6736 = frame;
                                                        if (_e6736.ground_color.w >= -0.5f) {
                                                            local_113 = 1f;
                                                        } else {
                                                            local_113 = 0f;
                                                        }
                                                        let _e6745 = local_113;
                                                        let _e6748 = up_10;
                                                        let _e6749 = sun_8;
                                                        let _e6754 = frame;
                                                        day_sun_w = ((_e6745 * smoothstep(0.06f, 0.3f, dot(_e6748, _e6749))) * (1f - clamp(_e6754.sky_color.w, 0f, 1f)));
                                                        loop {
                                                            let _e6765 = i_7;
                                                            let _e6766 = dyn_count;
                                                            if !((_e6765 < _e6766)) {
                                                                break;
                                                            }
                                                            {
                                                                let _e6772 = i_7;
                                                                let _e6775 = frame.dyn_light_pos[_e6772];
                                                                lpos = _e6775.xyz;
                                                                let _e6778 = i_7;
                                                                let _e6781 = frame.dyn_light_pos[_e6778];
                                                                radius = max(_e6781.w, 0.5f);
                                                                let _e6786 = lpos;
                                                                let _e6787 = v_position_1;
                                                                to_l = (_e6786 - _e6787);
                                                                let _e6790 = to_l;
                                                                let _e6791 = to_l;
                                                                d2_3 = dot(_e6790, _e6791);
                                                                let _e6794 = radius;
                                                                let _e6795 = radius;
                                                                r2_ = (_e6794 * _e6795);
                                                                let _e6798 = d2_3;
                                                                let _e6799 = r2_;
                                                                let _e6801 = d2_3;
                                                                if ((_e6798 >= _e6799) || (_e6801 < 0.0001f)) {
                                                                    continue;
                                                                }
                                                                let _e6805 = d2_3;
                                                                dist_3 = sqrt(_e6805);
                                                                let _e6808 = to_l;
                                                                let _e6809 = dist_3;
                                                                L = vec3<f32>((_e6808 / vec3(_e6809)));
                                                                let _e6814 = n_16;
                                                                let _e6815 = L;
                                                                ndl_l = max(dot(_e6814, _e6815), 0f);
                                                                let _e6820 = ndl_l;
                                                                if (_e6820 <= 0.001f) {
                                                                    continue;
                                                                }
                                                                let _e6823 = d2_3;
                                                                let _e6824 = r2_;
                                                                ratio = f32((_e6823 / _e6824));
                                                                let _e6829 = ratio;
                                                                let _e6830 = ratio;
                                                                win = clamp((1f - (_e6829 * _e6830)), 0f, 1f);
                                                                let _e6837 = win;
                                                                let _e6838 = win;
                                                                let _e6842 = d2_3;
                                                                att_3 = ((_e6837 * _e6838) / f32((1f + (0.28f * _e6842))));
                                                                let _e6848 = i_7;
                                                                let _e6851 = frame.dyn_light_col[_e6848];
                                                                raw_lc = _e6851.xyz;
                                                                let _e6854 = raw_lc;
                                                                let _e6856 = raw_lc;
                                                                let _e6861 = raw_lc;
                                                                let _e6863 = raw_lc;
                                                                is_red_brake = ((_e6854.x > (_e6856.y * 4.5f)) && (_e6861.x > (_e6863.z * 6f)));
                                                                let _e6870 = is_red_brake;
                                                                if _e6870 {
                                                                    let _e6873 = day_sun_w;
                                                                    local_114 = mix(1f, 0.05f, _e6873);
                                                                } else {
                                                                    let _e6877 = day_sun_w;
                                                                    local_114 = mix(1f, 0.65f, _e6877);
                                                                }
                                                                let _e6880 = local_114;
                                                                dyn_day_atten = _e6880;
                                                                let _e6882 = raw_lc;
                                                                let _e6883 = att_3;
                                                                let _e6884 = dyn_day_atten;
                                                                lcol = (_e6882 * (_e6883 * _e6884));
                                                                let _e6888 = dyn_diff;
                                                                let _e6889 = lcol;
                                                                let _e6890 = ndl_l;
                                                                dyn_diff = (_e6888 + (_e6889 * _e6890));
                                                                let _e6894 = w_spec_gain;
                                                                if (!(kMobileFast) && (_e6894 > 0.005f)) {
                                                                    {
                                                                        let _e6898 = L;
                                                                        let _e6899 = view;
                                                                        let _e6900 = safe_half_vec(_e6898, _e6899);
                                                                        H_l = _e6900;
                                                                        let _e6902 = n_16;
                                                                        let _e6903 = H_l;
                                                                        nh_l = clamp(dot(_e6902, _e6903), 0f, 1f);
                                                                        let _e6909 = i_7;
                                                                        let _e6912 = frame.dyn_light_col[_e6909];
                                                                        spec_s = max(_e6912.w, 0f);
                                                                        let _e6917 = dyn_spec;
                                                                        let _e6918 = lcol;
                                                                        let _e6919 = nh_l;
                                                                        let _e6920 = w_spec_pow;
                                                                        let _e6921 = safe_spec_pow(_e6919, _e6920);
                                                                        let _e6924 = w_spec_gain;
                                                                        let _e6925 = ndl_l;
                                                                        let _e6927 = spec_s;
                                                                        dyn_spec = (_e6917 + ((_e6918 * f32(_e6921)) * ((_e6924 * _e6925) * _e6927)));
                                                                    }
                                                                }
                                                            }
                                                            continuing {
                                                                let _e6769 = i_7;
                                                                i_7 = (_e6769 + 1i);
                                                            }
                                                        }
                                                        let _e6931 = colour_4;
                                                        let _e6932 = albedo_shaded;
                                                        let _e6933 = dyn_diff;
                                                        let _e6935 = dyn_spec;
                                                        let _e6937 = ao;
                                                        let _e6939 = draw;
                                                        colour_4 = (_e6931 + ((((_e6932 * _e6933) + _e6935) * _e6937) * _e6939.up.w));
                                                    }
                                                }
                                                let _e6944 = has_em;
                                                if _e6944 {
                                                    {
                                                        let _e6945 = v_emissive_thresh_1;
                                                        let _e6948 = v_emissive_thresh_1;
                                                        let _e6951 = frame;
                                                        lit_flag = smoothstep((_e6945 - 0.04f), (_e6948 + 0.04f), _e6951.sky_color.w);
                                                        let _e6956 = lit_flag;
                                                        let _e6957 = emissive_force;
                                                        em_gain = max(_e6956, _e6957);
                                                        let _e6960 = em_gain;
                                                        if (_e6960 > 0.002f) {
                                                            {
                                                                let _e6963 = v_uv0_1;
                                                                let _e6964 = draw;
                                                                em_uv_1 = (_e6963 * _e6964.tint.xy);
                                                                let _e6969 = has_lm;
                                                                if _e6969 {
                                                                    let _e6970 = em_uv_1;
                                                                    let _e6971 = textureSample(layer_c_tex, layer_c_smp, _e6970);
                                                                    local_115 = _e6971.xyz;
                                                                } else {
                                                                    let _e6973 = em_uv_1;
                                                                    let _e6974 = textureSample(light_map_tex, light_map_smp, _e6973);
                                                                    local_115 = _e6974.xyz;
                                                                }
                                                                let _e6977 = local_115;
                                                                em_1 = _e6977;
                                                                let _e6979 = colour_4;
                                                                let _e6980 = em_1;
                                                                let _e6981 = em_gain;
                                                                let _e6984 = frame;
                                                                let _e6989 = draw;
                                                                colour_4 = (_e6979 + (((_e6980 * _e6981) * (1.6f * _e6984.mat_water_shallow.w)) * _e6989.up.w));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e6998 = frame;
                                                let _e7005 = has_lm;
                                                let _e7006 = has_em;
                                                if (((!(kWorldDayOnly) && (kWorldPassMode != 2i)) && (_e6998.ground_color.w < -0.5f)) && (_e7005 || _e7006)) {
                                                    {
                                                        let _e7009 = draw;
                                                        ip = unpack2x16float(bitcast<u32>(_e7009.params.w));
                                                        let _e7015 = frame;
                                                        amb = _e7015.ambient_color.xyz;
                                                        let _e7019 = has_lm;
                                                        if _e7019 {
                                                            {
                                                                let _e7020 = flags;
                                                                if ((_e7020 & kFlagAoMap) != 0u) {
                                                                    let _e7024 = v_uv2_1;
                                                                    let _e7025 = textureSample(ao_map_tex, ao_map_smp, _e7024);
                                                                    local_116 = _e7025.y;
                                                                } else {
                                                                    local_116 = 1f;
                                                                }
                                                                let _e7029 = local_116;
                                                                ao_i = _e7029;
                                                                let _e7031 = t_1;
                                                                let _e7033 = ip;
                                                                let _e7036 = v_uv2_1;
                                                                let _e7037 = sample_light_map_clamp(_e7036);
                                                                let _e7039 = ao_i;
                                                                let _e7042 = amb;
                                                                colour_4 = ((_e7031.xyz * _e7033.x) * (_e7037.xyz + ((_e7039 + 0.05f) * _e7042)));
                                                                let _e7046 = has_em;
                                                                if _e7046 {
                                                                    let _e7047 = colour_4;
                                                                    let _e7048 = v_uv0_1;
                                                                    let _e7049 = draw;
                                                                    let _e7053 = textureSample(layer_c_tex, layer_c_smp, (_e7048 * _e7049.tint.xy));
                                                                    let _e7055 = ip;
                                                                    colour_4 = (_e7047 + (_e7053.xyz * _e7055.x));
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e7059 = t_1;
                                                                let _e7061 = ip;
                                                                let _e7064 = amb;
                                                                let _e7066 = v_uv0_1;
                                                                let _e7067 = draw;
                                                                let _e7071 = textureSample(light_map_tex, light_map_smp, (_e7066 * _e7067.tint.xy));
                                                                let _e7073 = ip;
                                                                colour_4 = (((_e7059.xyz * _e7061.x) * _e7064) + (_e7071.xyz * _e7073.x));
                                                            }
                                                        }
                                                        let _e7077 = colour_4;
                                                        let _e7078 = draw;
                                                        colour_4 = (_e7077 * _e7078.up.w);
                                                    }
                                                }
                                                let _e7082 = frame;
                                                let _e7087 = blend_2;
                                                let _e7090 = flags;
                                                let _e7096 = draw;
                                                if ((((_e7082.track_crowd_light.w > 0.5f) && (_e7087 == kOpaque)) && (_e7090 == 2049u)) && (abs((_e7096.params.w - 1f)) < 0.001f)) {
                                                    {
                                                        let _e7107 = n_16;
                                                        let _e7108 = up_10;
                                                        crowd_u = clamp((0.5f + (0.5f * dot(_e7107, _e7108))), 0f, 1f);
                                                        let _e7116 = frame;
                                                        c_dark = clamp(_e7116.track_crowd_dark.xyz, vec3(0.2f), vec3(1.5f));
                                                        let _e7125 = frame;
                                                        c_light = clamp(_e7125.track_crowd_light.xyz, vec3(0.5f), vec3(2f));
                                                        let _e7142 = crowd_u;
                                                        c_def = mix(vec3<f32>(0.501f, 0.521f, 0.541f), vec3<f32>(1.5f, 1.5f, 1.5f), vec3(_e7142));
                                                        let _e7146 = colour_4;
                                                        let _e7147 = c_dark;
                                                        let _e7148 = c_light;
                                                        let _e7149 = crowd_u;
                                                        let _e7152 = c_def;
                                                        colour_4 = (_e7146 * clamp((mix(_e7147, _e7148, vec3(_e7149)) / max(_e7152, vec3(0.1f))), vec3(0.55f), vec3(1.55f)));
                                                    }
                                                }
                                                let _e7163 = colour_4;
                                                let _e7164 = eye_dist;
                                                let _e7165 = view;
                                                let _e7167 = up_10;
                                                let _e7168 = sun_8;
                                                let _e7169 = apply_haze_dir(_e7163, _e7164, -(_e7165), _e7167, _e7168);
                                                colour_4 = _e7169;
                                                let _e7176 = blend_2;
                                                if ((kWorldPassMode == 2i) || ((kWorldPassMode == 3i) && (_e7176 == kCoverage))) {
                                                    {
                                                        let _e7180 = a2c_alpha;
                                                        alpha = _e7180;
                                                    }
                                                } else {
                                                    let _e7186 = blend_2;
                                                    if (((kWorldPassMode == 3i) || (kWorldPassMode == 5i)) && (_e7186 == kAlpha)) {
                                                        {
                                                            let _e7189 = flags;
                                                            let _e7193 = flags;
                                                            if (((_e7189 & kFlagVertexFade) != 0u) && ((_e7193 & kFlagDecalNoise) != 0u)) {
                                                                {
                                                                    let _e7198 = draw;
                                                                    c4_ = unpack2x16float(bitcast<u32>(_e7198.params.w));
                                                                    let _e7204 = v_uv0_1;
                                                                    let _e7205 = draw;
                                                                    let _e7209 = textureSample(splat_map_tex, splat_map_smp, (_e7204 * _e7205.tint.zw));
                                                                    mask_s = _e7209;
                                                                    let _e7211 = c4_;
                                                                    if (_e7211.y < 0f) {
                                                                        {
                                                                            let _e7215 = mask_s;
                                                                            if (_e7215.w < 0.99f) {
                                                                                let _e7219 = mask_s;
                                                                                local_117 = _e7219.w;
                                                                            } else {
                                                                                let _e7221 = mask_s;
                                                                                local_117 = dot(_e7221.xyz, vec3(0.3333f));
                                                                            }
                                                                            let _e7227 = local_117;
                                                                            mask_val = _e7227;
                                                                            let _e7229 = t_1;
                                                                            let _e7231 = mask_val;
                                                                            let _e7235 = v_colour_1;
                                                                            alpha = ((_e7229.w * _e7231) * smoothstep(0.02f, 0.98f, clamp(_e7235.w, 0f, 1f)));
                                                                        }
                                                                    } else {
                                                                        {
                                                                            let _e7242 = mask_s;
                                                                            if (_e7242.w < 0.99f) {
                                                                                let _e7246 = mask_s;
                                                                                local_118 = _e7246.w;
                                                                            } else {
                                                                                let _e7248 = mask_s;
                                                                                local_118 = dot(_e7248.xyz, vec3(0.3333f));
                                                                            }
                                                                            let _e7254 = local_118;
                                                                            noise_v = _e7254;
                                                                            let _e7256 = c4_;
                                                                            gain = min(abs(_e7256.x), 3.5f);
                                                                            let _e7262 = c4_;
                                                                            namp = min(abs(_e7262.y), 2.5f);
                                                                            let _e7269 = gain;
                                                                            let _e7270 = v_colour_1;
                                                                            let _e7276 = namp;
                                                                            let _e7277 = noise_v;
                                                                            fade = clamp(((0.5f + (_e7269 * (_e7270.w - 0.5f))) - (_e7276 * (_e7277 - 0.5f))), 0f, 1f);
                                                                            let _e7286 = t_1;
                                                                            let _e7288 = fade;
                                                                            alpha = (_e7286.w * _e7288);
                                                                        }
                                                                    }
                                                                }
                                                            } else {
                                                                let _e7290 = flags;
                                                                if ((_e7290 & kFlagRoad) != 0u) {
                                                                    {
                                                                        let _e7295 = v_colour_1;
                                                                        let _e7304 = eye_dist;
                                                                        alpha = ((1f - clamp(_e7295.z, 0f, 1f)) * (1f - smoothstep(100f, 200f, f32(_e7304))));
                                                                    }
                                                                } else {
                                                                    let _e7309 = flags;
                                                                    if ((_e7309 & kFlagVertexLit) != 0u) {
                                                                        {
                                                                            let _e7313 = t_1;
                                                                            alpha = clamp(_e7313.w, 0f, 1f);
                                                                        }
                                                                    } else {
                                                                        {
                                                                            let _e7318 = t_1;
                                                                            let _e7320 = flags;
                                                                            if ((_e7320 & kFlagVertexFade) != 0u) {
                                                                                let _e7324 = v_colour_1;
                                                                                local_119 = _e7324.x;
                                                                            } else {
                                                                                let _e7326 = v_colour_1;
                                                                                local_119 = _e7326.w;
                                                                            }
                                                                            let _e7329 = local_119;
                                                                            alpha = (_e7318.w * _e7329);
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e7331 = colour_4;
                                                let _e7332 = out_rgb(_e7331);
                                                encoded_2 = _e7332;
                                                let _e7334 = blend_2;
                                                if (_e7334 == kAlpha) {
                                                    {
                                                        let _e7336 = encoded_2;
                                                        let _e7337 = alpha;
                                                        let _e7338 = (_e7336 * _e7337);
                                                        let _e7339 = alpha;
                                                        out_color = vec4<f32>(_e7338.x, _e7338.y, _e7338.z, _e7339);
                                                        return;
                                                    }
                                                } else {
                                                    let _e7344 = blend_2;
                                                    if ((_e7344 == kOpaque) && kLinearOut) {
                                                        {
                                                            let _e7347 = encoded_2;
                                                            let _e7348 = surf_gloss;
                                                            out_color = vec4<f32>(_e7347.x, _e7347.y, _e7347.z, _e7348);
                                                            return;
                                                        }
                                                    } else {
                                                        {
                                                            let _e7353 = encoded_2;
                                                            let _e7354 = alpha;
                                                            out_color = vec4<f32>(_e7353.x, _e7353.y, _e7353.z, _e7354);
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
