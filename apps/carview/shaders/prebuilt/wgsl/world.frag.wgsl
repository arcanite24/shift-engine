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
                    let _e366 = frame;
                    sc_ang = pow(clamp(dot(_e360, _e361), 0f, 1f), max(_e366.fog_scatter.w, 1f));
                    let _e373 = fog_col;
                    let _e374 = frame;
                    let _e377 = sc_dist;
                    let _e378 = sc_ang;
                    fog_col = mix(_e373, _e374.fog_scatter.xyz, vec3((_e377 * _e378)));
                }
            }
            let _e382 = colour_1;
            let _e384 = fog_amt_1;
            let _e387 = fog_amt_1;
            let _e388 = fog_col;
            return ((_e382 * (1f - _e384)) + (_e387 * _e388));
        }
    }
    let _e392 = d_2;
    f_2 = (kFogMax * (1f - exp((-(max((_e392 - kFogNear), 0f)) / 1786f))));
    let _e407 = colour_1;
    let _e408 = view_dir_1;
    let _e409 = up_7;
    let _e410 = sun_5;
    let _e411 = haze_colour(_e408, _e409, _e410);
    let _e412 = f_2;
    return mix(_e407, _e411, vec3(_e412));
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
    let _e227 = fast_1tap_1;
    if ((kMobileFast && _e227) && !(kThreeCascades)) {
        let _e231 = p_11;
        let _e232 = n_5;
        let _e233 = sun_shadow_fast_1tap(_e231, _e232);
        return _e233;
    }
    let _e242 = p_11;
    let _e243 = n_5;
    let _e260 = select_sun_cascade(_e242, _e243, (&sc_1), (&layer_4), (&c_scale), (&fade_out), (&use_pcss), (&sc2_), (&layer2_), (&blend));
    if !(_e260) {
        return 1f;
    }
    let _e263 = allow_pcss_1;
    let _e264 = use_pcss;
    if (_e263 && _e264) {
        let _e266 = frame;
        local_17 = _e266.shadow_mid_bias.z;
    } else {
        local_17 = 0f;
    }
    let _e271 = local_17;
    pcss_mode_2 = _e271;
    let _e273 = sc_1;
    let _e274 = layer_4;
    let _e275 = pcss_mode_2;
    let _e276 = c_scale;
    let _e277 = fast_1tap_1;
    let _e278 = use_pcss;
    let _e281 = sample_cascade_pcss(_e273, _e274, _e275, _e276, (_e277 || !(_e278)));
    lit_3 = _e281;
    let _e283 = blend;
    if (_e283 > 0.001f) {
        {
            let _e286 = lit_3;
            let _e287 = sc2_;
            let _e288 = layer2_;
            let _e290 = sample_cascade_pcf(_e287, _e288, true);
            let _e291 = blend;
            lit_3 = mix(_e286, _e290, _e291);
        }
    }
    let _e293 = lit_3;
    let _e295 = fade_out;
    return clamp(mix(_e293, 1f, _e295), 0f, 1f);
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
    var bb_albedo: vec3<f32>;
    var bb_ndl: f32;
    var bb_raw_sh: f32 = 1f;
    var bb_sv: f32;
    var bb_shade: f32;
    var bb_day_bounce: f32;
    var bb_hemi: vec3<f32>;
    var bb_col: vec3<f32>;
    var bb_sss_vis: f32;
    var bb_bsd: f32;
    var bb_bs: f32;
    var bb_rw: f32;
    var cov_up: vec3<f32>;
    var cov_sun: vec3<f32>;
    var cov_to_eye: vec3<f32>;
    var cov_eye_dist: f32;
    var cov_view: vec3<f32>;
    var local_32: vec3<f32>;
    var cov_n: vec3<f32>;
    var local_33: vec4<f32>;
    var local_34: vec4<f32>;
    var cov_t: vec4<f32>;
    var cvc: vec3<f32>;
    var local_35: f32;
    var cov_ao: f32;
    var local_36: vec3<f32>;
    var cov_sun_col: vec3<f32>;
    var local_37: vec3<f32>;
    var cov_sky_col: vec3<f32>;
    var local_38: vec3<f32>;
    var cov_gnd_col: vec3<f32>;
    var local_39: f32;
    var cov_sh_scale: f32;
    var cov_ndl: f32;
    var cov_raw_sh: f32 = 1f;
    var cov_shade: f32;
    var cov_is_prop: bool;
    var cov_day_bounce: f32;
    var local_40: vec3<f32>;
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
    var att: f32;
    var edge: f32;
    var nl_hl: f32;
    var facing: f32;
    var em_f: f32;
    var em_g: f32;
    var em_uv: vec2<f32>;
    var local_41: vec3<f32>;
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
    var local_42: f32;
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
    var local_43: vec3<f32>;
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
    var local_44: vec3<f32>;
    var local_45: vec3<f32>;
    var sun_col: vec3<f32>;
    var local_46: vec3<f32>;
    var sky_col: vec3<f32>;
    var local_47: vec3<f32>;
    var gnd_col: vec3<f32>;
    var local_48: f32;
    var shadow_scale: f32;
    var t_sec: f32;
    var wp: vec2<f32>;
    var t_x: vec3<f32>;
    var t_z: vec3<f32>;
    var t_proj: vec3<f32>;
    var local_49: vec3<f32>;
    var t_hat: vec3<f32>;
    var b_hat: vec3<f32>;
    var has_authored_flow_uv: bool;
    var nw: vec3<f32>;
    var wuv_a: vec2<f32>;
    var wuv_b: vec2<f32>;
    var na: vec2<f32>;
    var local_50: vec2<f32>;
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
    var local_51: vec3<f32>;
    var refl: vec3<f32>;
    var amb_w: vec3<f32>;
    var e_lit: vec3<f32>;
    var local_52: vec3<f32>;
    var c_deep: vec3<f32>;
    var local_53: vec3<f32>;
    var c_shallow: vec3<f32>;
    var c_body: vec3<f32>;
    var c_base: vec3<f32>;
    var sun_above: f32;
    var h_w: vec3<f32>;
    var nh_3: f32;
    var local_54: f32;
    var shade_w: f32;
    var spec_col: vec3<f32>;
    var w_col: vec3<f32>;
    var local_55: i32;
    var hl_cap_w: i32;
    var hl_count_w: i32;
    var hl_night_w: f32;
    var local_56: f32;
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
    var local_57: f32;
    var base_opac: f32;
    var wa: f32;
    var local_58: vec4<f32>;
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
    var local_59: vec4<f32>;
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
    var local_60: f32;
    var rn_spec: f32;
    var r_mod: vec3<f32>;
    var vc: vec3<f32>;
    var local_61: vec3<f32>;
    var vc_1: vec3<f32>;
    var local_62: vec3<f32>;
    var add_col: vec4<f32>;
    var t_sec_1: f32;
    var base_uv: vec2<f32>;
    var f1_: vec4<f32>;
    var f2_: vec4<f32>;
    var op: vec4<f32>;
    var local_63: f32;
    var sun_above_a: f32;
    var foam_lit: vec3<f32>;
    var add_lin: vec3<f32>;
    var a_fw: f32;
    var local_64: f32;
    var n_16: vec3<f32>;
    var spec_slot_is_norm_b: bool = false;
    var explicit_norm_b: bool;
    var sp_avg: vec4<f32>;
    var local_65: f32;
    var local_66: f32;
    var local_67: f32;
    var nm_near: f32;
    var local_68: f32;
    var local_69: f32;
    var local_70: f32;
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
    var local_71: vec3<f32>;
    var n_h0_: vec3<f32>;
    var n_h1_: vec3<f32>;
    var n_m: vec3<f32>;
    var n_l2_: f32;
    var local_72: vec3<f32>;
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
    var local_73: vec3<f32>;
    var sh_pos: vec3<f32>;
    var local_74: vec3<f32>;
    var s_val: f32;
    var local_75: f32;
    var local_76: f32;
    var shade: f32;
    var local_77: f32;
    var ibl_amb: f32;
    var is_prop_pix: bool;
    var is_veg_pix: bool;
    var local_78: f32;
    var day_bounce: f32;
    var local_79: f32;
    var local_80: f32;
    var amb_day_gain: f32;
    var local_81: vec3<f32>;
    var hemi_amb: vec3<f32>;
    var emissive_force: f32;
    var has_lm: bool;
    var has_em: bool;
    var lm_irrad: vec3<f32> = vec3(0f);
    var lm_gain: f32;
    var is_terrain_or_road: bool;
    var local_82: f32;
    var vcol_a_dark: f32;
    var albedo_shaded: vec3<f32>;
    var local_83: vec3<f32>;
    var sh_amb_mod: vec3<f32>;
    var local_84: f32;
    var ndl_eff: f32;
    var light: vec3<f32>;
    var colour_4: vec3<f32>;
    var is_tree_foliage: bool;
    var is_foliage_sss: bool;
    var sun_elev_fol: f32;
    var sss_vis: f32;
    var bs_d: f32;
    var back_scatter: f32;
    var rim_wrap: f32;
    var local_85: f32;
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
    var local_86: f32;
    var dirt_road: f32;
    var road_asphalt_w: f32;
    var road_day: f32;
    var nv_road: f32;
    var road_refl_dir: vec3<f32>;
    var rs_dot: f32;
    var rs2_: f32;
    var local_87: f32;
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
    var local_88: vec3<f32>;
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
    var local_89: f32;
    var road_spec_scale: f32;
    var local_90: f32;
    var road_gloss: f32;
    var rp: vec2<f32>;
    var local_91: f32;
    var aa_gloss_cap: f32;
    var eff_gloss: f32;
    var local_92: f32;
    var fres_r: f32;
    var nh_r: f32;
    var nh_r2_: f32;
    var road_sun_vis: f32;
    var local_93: f32;
    var broad_spec: f32;
    var spec_r: f32;
    var local_94: f32;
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
    var local_95: i32;
    var local_96: i32;
    var hl_cap: i32;
    var hl_count: i32;
    var hl_night: f32;
    var local_97: f32;
    var hl_max_dist: f32;
    var local_98: f32;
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
    var att_2: f32;
    var edge_2: f32;
    var nl_hl_2: f32;
    var facing_2: f32;
    var local_99: vec3<f32>;
    var hl_road_spec: vec3<f32>;
    var local_100: i32;
    var dyn_cap: i32;
    var dyn_count: i32;
    var dyn_diff: vec3<f32> = vec3(0f);
    var dyn_spec: vec3<f32> = vec3(0f);
    var local_101: f32;
    var w_spec_pow: f32;
    var local_102: f32;
    var local_103: f32;
    var local_104: f32;
    var w_spec_gain: f32;
    var local_105: f32;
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
    var local_106: f32;
    var dyn_day_atten: f32;
    var lcol: vec3<f32>;
    var H_l: vec3<f32>;
    var nh_l: f32;
    var spec_s: f32;
    var lit_flag: f32;
    var em_gain: f32;
    var em_uv_1: vec2<f32>;
    var local_107: vec3<f32>;
    var em_1: vec3<f32>;
    var ip: vec2<f32>;
    var amb: vec3<f32>;
    var local_108: f32;
    var ao_i: f32;
    var crowd_u: f32;
    var c_dark: vec3<f32>;
    var c_light: vec3<f32>;
    var c_def: vec3<f32>;
    var alpha: f32 = 1f;
    var c4_: vec2<f32>;
    var mask_s: vec4<f32>;
    var local_109: f32;
    var mask_val: f32;
    var local_110: f32;
    var noise_v: f32;
    var gain: f32;
    var namp: f32;
    var fade: f32;
    var local_111: f32;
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
                    let _e682 = early_cutout_t;
                    let _e685 = v_colour_1;
                    bb_albedo = (_e682.xyz * (1.85f * pow(max(_e685.xyz, vec3(0f)), vec3(1.35f))));
                    let _e696 = bb_n;
                    let _e697 = bb_sun;
                    bb_ndl = max(dot(_e696, _e697), 0f);
                    let _e704 = bb_sh_scale;
                    let _e709 = bb_eye_dist;
                    if ((_e704 > 0.001f) && ((!(kMobileFast) || kThreeCascades) || (_e709 < 420f))) {
                        {
                            let _e714 = v_position_1;
                            let _e715 = bb_up;
                            let _e718 = sun_shadow(_e714, _e715, false, true);
                            bb_sv = _e718;
                            let _e722 = bb_sv;
                            bb_raw_sh = mix(0.32f, 1f, _e722);
                        }
                    }
                    let _e725 = bb_raw_sh;
                    let _e726 = bb_sh_scale;
                    bb_shade = mix(1f, _e725, _e726);
                    let _e732 = bb_up;
                    let _e733 = bb_sun;
                    let _e737 = frame;
                    bb_day_bounce = (smoothstep(-0.02f, 0.18f, dot(_e732, _e733)) * (1f - clamp(_e737.sky_color.w, 0f, 1f)));
                    let _e746 = bb_gnd_col;
                    let _e747 = bb_sky_col;
                    let _e750 = bb_n;
                    let _e751 = bb_up;
                    let _e759 = bb_day_bounce;
                    bb_hemi = (mix(_e746, _e747, vec3((0.5f + (0.5f * dot(_e750, _e751))))) * mix(1f, 1.24f, _e759));
                    let _e763 = bb_albedo;
                    let _e764 = bb_sun_col;
                    let _e767 = bb_day_bounce;
                    let _e770 = bb_ndl;
                    let _e772 = bb_shade;
                    let _e774 = bb_hemi;
                    let _e777 = draw;
                    bb_col = ((_e763 * ((((_e764 * mix(1f, 1.36f, _e767)) * _e770) * _e772) + _e774)) * _e777.up.w);
                    let _e784 = bb_up;
                    let _e785 = bb_sun;
                    bb_sss_vis = smoothstep(0.02f, 0.22f, clamp(dot(_e784, _e785), 0f, 1f));
                    let _e792 = bb_sss_vis;
                    if (_e792 > 0.001f) {
                        {
                            let _e795 = bb_view;
                            let _e796 = bb_sun;
                            bb_bsd = clamp(dot(_e795, -(_e796)), 0f, 1f);
                            let _e803 = bb_bsd;
                            bb_bs = pow(_e803, 1.8f);
                            let _e807 = bb_n;
                            let _e809 = bb_sun;
                            bb_rw = clamp(((dot(-(_e807), _e809) * 0.5f) + 0.5f), 0f, 1f);
                            let _e819 = bb_col;
                            let _e820 = bb_albedo;
                            let _e825 = frame;
                            let _e830 = bb_sun_col;
                            let _e832 = bb_bs;
                            let _e835 = bb_rw;
                            let _e842 = bb_shade;
                            let _e846 = bb_sss_vis;
                            let _e849 = draw;
                            bb_col = (_e819 + ((((((_e820 * (vec3<f32>(1.26f, 1.08f, 0.74f) * _e825.mat_foliage_water.xyz)) * _e830) * ((_e832 * 0.62f) + (_e835 * 0.38f))) * mix(0.5f, 1f, _e842)) * (0.66f * _e846)) * _e849.up.w));
                        }
                    }
                    let _e854 = bb_col;
                    let _e855 = bb_eye_dist;
                    let _e856 = bb_view;
                    let _e858 = bb_up;
                    let _e859 = bb_sun;
                    let _e860 = apply_haze_dir(_e854, _e855, -(_e856), _e858, _e859);
                    bb_col = _e860;
                    let _e861 = bb_col;
                    let _e862 = out_rgb(_e861);
                    let _e863 = early_a2c_alpha;
                    out_color = vec4<f32>(_e862.x, _e862.y, _e862.z, _e863);
                    return;
                }
            } else {
                if (kMobileFast && (kWorldPassMode == 2i)) {
                    {
                        let _e871 = draw;
                        cov_up = _e871.up.xyz;
                        let _e875 = draw;
                        cov_sun = _e875.sun.xyz;
                        let _e879 = frame;
                        let _e882 = v_position_1;
                        cov_to_eye = (_e879.eye.xyz - _e882);
                        let _e885 = cov_to_eye;
                        cov_eye_dist = length(_e885);
                        let _e888 = cov_to_eye;
                        let _e889 = cov_eye_dist;
                        cov_view = vec3<f32>((_e888 / vec3(max(_e889, 0.0001f))));
                        let _e896 = v_normal_1;
                        let _e897 = v_normal_1;
                        if (dot(_e896, _e897) > 0.00000001f) {
                            let _e901 = v_normal_1;
                            local_32 = normalize(_e901);
                        } else {
                            let _e903 = cov_up;
                            local_32 = _e903;
                        }
                        let _e905 = local_32;
                        cov_n = _e905;
                        let _e907 = cov_n;
                        let _e908 = cov_view;
                        if (dot(_e907, _e908) < 0f) {
                            let _e912 = cov_n;
                            cov_n = -(_e912);
                        }
                        let _e914 = have_early_cutout;
                        if _e914 {
                            let _e915 = early_cutout_t;
                            local_34 = _e915;
                        } else {
                            let _e916 = flags;
                            if ((_e916 & kFlagTextured) != 0u) {
                                let _e920 = v_uv0_1;
                                let _e921 = draw;
                                let _e925 = textureSample(albedo_tex, albedo_smp, (_e920 * _e921.tint.xy));
                                local_33 = _e925;
                            } else {
                                let _e926 = draw;
                                let _e928 = _e926.tint.xyz;
                                local_33 = vec4<f32>(_e928.x, _e928.y, _e928.z, 1f);
                            }
                            let _e935 = local_33;
                            local_34 = _e935;
                        }
                        let _e937 = local_34;
                        cov_t = _e937;
                        let _e939 = flags;
                        if ((_e939 & kFlagVertexLit) != 0u) {
                            {
                                let _e943 = v_colour_1;
                                cvc = max(_e943.xyz, vec3(0f));
                                let _e949 = cov_t;
                                let _e951 = cov_t;
                                let _e953 = cvc;
                                let _e954 = cvc;
                                let _e956 = (_e951.xyz * (_e953 * _e954));
                                cov_t.x = _e956.x;
                                cov_t.y = _e956.y;
                                cov_t.z = _e956.z;
                            }
                        }
                        let _e963 = flags;
                        if ((_e963 & kFlagAoMap) != 0u) {
                            let _e969 = v_uv2_1;
                            let _e970 = textureSample(ao_map_tex, ao_map_smp, _e969);
                            local_35 = (0.05f + (0.95f * _e970.y));
                        } else {
                            local_35 = 1f;
                        }
                        let _e976 = local_35;
                        cov_ao = _e976;
                        let _e978 = frame;
                        if (_e978.sun_color.w >= 0f) {
                            let _e983 = frame;
                            local_36 = _e983.sun_color.xyz;
                        } else {
                            local_36 = kSunColour;
                        }
                        let _e987 = local_36;
                        cov_sun_col = _e987;
                        let _e989 = frame;
                        if (_e989.sun_color.w >= 0f) {
                            let _e994 = frame;
                            local_37 = _e994.sky_color.xyz;
                        } else {
                            local_37 = kSkyColour;
                        }
                        let _e998 = local_37;
                        cov_sky_col = _e998;
                        let _e1000 = frame;
                        if (_e1000.sun_color.w >= 0f) {
                            let _e1005 = frame;
                            local_38 = _e1005.ground_color.xyz;
                        } else {
                            local_38 = kGroundColour;
                        }
                        let _e1009 = local_38;
                        cov_gnd_col = _e1009;
                        let _e1011 = frame;
                        if (_e1011.track_light_color.w > 0.5f) {
                            let _e1016 = cov_sun_col;
                            let _e1017 = frame;
                            cov_sun_col = (_e1016 * _e1017.track_light_color.xyz);
                        }
                        let _e1021 = frame;
                        if (_e1021.track_dark_color.w > 0.001f) {
                            {
                                let _e1026 = cov_gnd_col;
                                let _e1027 = frame;
                                let _e1030 = frame;
                                cov_gnd_col = mix(_e1026, _e1027.track_dark_color.xyz, vec3(clamp(_e1030.track_dark_color.w, 0f, 1f)));
                            }
                        }
                        let _e1038 = frame;
                        if (_e1038.sun_color.w >= 0f) {
                            let _e1043 = frame;
                            local_39 = clamp(_e1043.sun_color.w, 0f, 1f);
                        } else {
                            let _e1049 = frame;
                            local_39 = clamp(_e1049.shadow.z, 0f, 1f);
                        }
                        let _e1056 = local_39;
                        cov_sh_scale = _e1056;
                        let _e1058 = cov_n;
                        let _e1059 = cov_sun;
                        cov_ndl = max(dot(_e1058, _e1059), 0f);
                        let _e1066 = cov_sh_scale;
                        let _e1069 = cov_ndl;
                        let _e1075 = cov_eye_dist;
                        if (((_e1066 > 0.001f) && (_e1069 > 0f)) && ((!(kMobileFast) || kThreeCascades) || (_e1075 < 420f))) {
                            {
                                let _e1080 = v_position_1;
                                let _e1081 = cov_n;
                                let _e1084 = sun_shadow(_e1080, _e1081, false, true);
                                cov_raw_sh = _e1084;
                            }
                        }
                        let _e1086 = cov_raw_sh;
                        let _e1087 = cov_sh_scale;
                        cov_shade = mix(1f, _e1086, _e1087);
                        let _e1090 = flags;
                        cov_is_prop = ((_e1090 & 896u) != 0u);
                        let _e1103 = cov_up;
                        let _e1104 = cov_sun;
                        let _e1108 = frame;
                        cov_day_bounce = (smoothstep(-0.02f, 0.18f, dot(_e1103, _e1104)) * (1f - clamp(_e1108.sky_color.w, 0f, 1f)));
                        let _e1117 = cov_is_prop;
                        if _e1117 {
                            let _e1119 = cov_sky_col;
                            let _e1122 = cov_gnd_col;
                            local_40 = ((0.7f * _e1119) + (0.3f * _e1122));
                        } else {
                            let _e1125 = cov_gnd_col;
                            let _e1126 = cov_sky_col;
                            let _e1129 = cov_n;
                            let _e1130 = cov_up;
                            local_40 = mix(_e1125, _e1126, vec3((0.5f + (0.5f * dot(_e1129, _e1130)))));
                        }
                        let _e1137 = local_40;
                        let _e1140 = cov_day_bounce;
                        cov_hemi = (_e1137 * mix(1f, 1.24f, _e1140));
                        let _e1144 = cov_t;
                        let _e1146 = cov_sun_col;
                        let _e1149 = cov_day_bounce;
                        let _e1152 = cov_ndl;
                        let _e1154 = cov_shade;
                        let _e1156 = cov_hemi;
                        let _e1158 = cov_ao;
                        let _e1161 = draw;
                        cov_col = ((_e1144.xyz * (((((_e1146 * mix(1f, 1.36f, _e1149)) * _e1152) * _e1154) + _e1156) * _e1158)) * _e1161.up.w);
                        let _e1166 = flags;
                        if ((_e1166 & 393216u) == 393216u) {
                            {
                                let _e1177 = cov_up;
                                let _e1178 = cov_sun;
                                cov_sss_vis = smoothstep(0.02f, 0.22f, clamp(dot(_e1177, _e1178), 0f, 1f));
                                let _e1185 = cov_sss_vis;
                                if (_e1185 > 0.001f) {
                                    {
                                        let _e1188 = cov_view;
                                        let _e1189 = cov_sun;
                                        cbsd = clamp(dot(_e1188, -(_e1189)), 0f, 1f);
                                        let _e1196 = cbsd;
                                        cbs = pow(_e1196, 1.8f);
                                        let _e1200 = cov_n;
                                        let _e1202 = cov_sun;
                                        crw = clamp(((dot(-(_e1200), _e1202) * 0.5f) + 0.5f), 0f, 1f);
                                        let _e1212 = cov_col;
                                        let _e1213 = cov_t;
                                        let _e1219 = frame;
                                        let _e1224 = cov_sun_col;
                                        let _e1226 = cbs;
                                        let _e1229 = crw;
                                        let _e1236 = cov_shade;
                                        let _e1240 = cov_sss_vis;
                                        let _e1243 = cov_ao;
                                        let _e1245 = draw;
                                        cov_col = (_e1212 + (((((((_e1213.xyz * (vec3<f32>(1.26f, 1.08f, 0.74f) * _e1219.mat_foliage_water.xyz)) * _e1224) * ((_e1226 * 0.62f) + (_e1229 * 0.38f))) * mix(0.5f, 1f, _e1236)) * (0.72f * _e1240)) * _e1243) * _e1245.up.w));
                                    }
                                }
                            }
                        }
                        let _e1253 = cov_eye_dist;
                        if ((!(kEnvProbe) && !(kWorldDayOnly)) && (_e1253 < 42f)) {
                            {
                                let _e1257 = headlights;
                                chl_count = min(i32((_e1257.count_night.x + 0.5f)), 2i);
                                let _e1266 = headlights;
                                chl_night = _e1266.count_night.y;
                                let _e1270 = chl_count;
                                let _e1273 = chl_night;
                                if ((_e1270 > 0i) && (_e1273 > 0.02f)) {
                                    {
                                        loop {
                                            let _e1282 = i_4;
                                            let _e1283 = chl_count;
                                            if !((_e1282 < _e1283)) {
                                                break;
                                            }
                                            {
                                                let _e1289 = i_4;
                                                let _e1292 = headlights.beams[_e1289];
                                                origin = _e1292.origin_range.xyz;
                                                let _e1296 = i_4;
                                                let _e1299 = headlights.beams[_e1296];
                                                range = _e1299.origin_range.w;
                                                let _e1303 = v_position_1;
                                                let _e1304 = origin;
                                                to_p = (_e1303 - _e1304);
                                                let _e1307 = to_p;
                                                let _e1308 = to_p;
                                                d2_ = dot(_e1307, _e1308);
                                                let _e1311 = d2_;
                                                let _e1312 = range;
                                                let _e1313 = range;
                                                let _e1316 = d2_;
                                                if ((_e1311 >= (_e1312 * _e1313)) || (_e1316 < 0.04f)) {
                                                    continue;
                                                }
                                                let _e1320 = to_p;
                                                let _e1321 = i_4;
                                                let _e1324 = headlights.beams[_e1321];
                                                if (dot(_e1320, _e1324.dir_power.xyz) <= 0.15f) {
                                                    continue;
                                                }
                                                let _e1330 = i_4;
                                                let _e1333 = headlights.beams[_e1330];
                                                let _e1335 = v_position_1;
                                                c_11 = (_e1333.proj * vec4<f32>(_e1335.x, _e1335.y, _e1335.z, 1f));
                                                let _e1343 = c_11;
                                                if (_e1343.w <= 0.05f) {
                                                    continue;
                                                }
                                                let _e1347 = c_11;
                                                let _e1349 = c_11;
                                                buv = (((_e1347.xy / vec2(_e1349.w)) * 0.5f) + vec2(0.5f));
                                                let _e1359 = buv;
                                                let _e1363 = buv;
                                                let _e1368 = buv;
                                                let _e1373 = buv;
                                                if ((((_e1359.x <= 0f) || (_e1363.x >= 1f)) || (_e1368.y <= 0f)) || (_e1373.y >= 1f)) {
                                                    continue;
                                                }
                                                let _e1378 = buv;
                                                let _e1379 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e1378);
                                                ck = _e1379;
                                                let _e1381 = ck;
                                                let _e1383 = ck;
                                                let _e1386 = ck;
                                                let _e1389 = ck;
                                                pat = (max(max(_e1381.x, _e1383.y), _e1386.z) * max(_e1389.w, 0.25f));
                                                let _e1395 = d2_;
                                                dist = sqrt(_e1395);
                                                let _e1399 = dist;
                                                let _e1400 = range;
                                                att = pow(clamp((1f - (_e1399 / _e1400)), 0f, 1f), 1.65f);
                                                let _e1411 = buv;
                                                let _e1418 = buv;
                                                let _e1426 = buv;
                                                let _e1434 = buv;
                                                edge = (((smoothstep(0f, 0.22f, f32(_e1411.x)) * (1f - smoothstep(0.78f, 1f, f32(_e1418.x)))) * smoothstep(0f, 0.16f, f32(_e1426.y))) * (1f - smoothstep(0.84f, 1f, f32(_e1434.y))));
                                                let _e1441 = cov_n;
                                                let _e1442 = to_p;
                                                let _e1444 = dist;
                                                nl_hl = dot(_e1441, vec3<f32>((-(_e1442) / vec3(_e1444))));
                                                let _e1453 = nl_hl;
                                                let _e1457 = nl_hl;
                                                facing = (smoothstep(-0.05f, 0.04f, _e1453) * mix(0.28f, 1f, clamp(_e1457, 0f, 1f)));
                                                let _e1464 = chl_sum;
                                                let _e1465 = i_4;
                                                let _e1468 = headlights.beams[_e1465];
                                                let _e1476 = pat;
                                                let _e1478 = att;
                                                let _e1480 = edge;
                                                let _e1482 = facing;
                                                let _e1484 = i_4;
                                                let _e1487 = headlights.beams[_e1484];
                                                chl_sum = (_e1464 + ((((((_e1468.color.xyz * vec3<f32>(1f, 0.97f, 0.9f)) * _e1476) * _e1478) * _e1480) * _e1482) * _e1487.dir_power.w));
                                            }
                                            continuing {
                                                let _e1286 = i_4;
                                                i_4 = (_e1286 + 1i);
                                            }
                                        }
                                        let _e1492 = chl_sum;
                                        let _e1495 = chl_sum;
                                        chl_sum = (_e1492 / (vec3(1f) + (_e1495 * 0.22f)));
                                        let _e1500 = cov_col;
                                        let _e1501 = cov_t;
                                        let _e1503 = chl_sum;
                                        let _e1505 = chl_night;
                                        let _e1507 = draw;
                                        cov_col = (_e1500 + (((_e1501.xyz * _e1503) * _e1505) * _e1507.up.w));
                                    }
                                }
                            }
                        }
                        let _e1512 = flags;
                        if ((_e1512 & kFlagEmissiveMap) != 0u) {
                            {
                                let _e1516 = draw;
                                let _e1519 = draw;
                                em_f = clamp(((_e1516.params.z - floor((_e1519.params.z + 0.01f))) / 0.45f), 0f, 1f);
                                let _e1532 = v_emissive_thresh_1;
                                let _e1535 = v_emissive_thresh_1;
                                let _e1538 = frame;
                                let _e1542 = em_f;
                                em_g = max(smoothstep((_e1532 - 0.04f), (_e1535 + 0.04f), _e1538.sky_color.w), _e1542);
                                let _e1545 = em_g;
                                if (_e1545 > 0.002f) {
                                    {
                                        let _e1548 = v_uv0_1;
                                        let _e1549 = draw;
                                        em_uv = (_e1548 * _e1549.tint.xy);
                                        let _e1554 = flags;
                                        if ((_e1554 & kFlagLightMap) != 0u) {
                                            let _e1558 = em_uv;
                                            let _e1559 = textureSample(layer_c_tex, layer_c_smp, _e1558);
                                            local_41 = _e1559.xyz;
                                        } else {
                                            let _e1561 = em_uv;
                                            let _e1562 = textureSample(light_map_tex, light_map_smp, _e1561);
                                            local_41 = _e1562.xyz;
                                        }
                                        let _e1565 = local_41;
                                        em = _e1565;
                                        let _e1567 = cov_col;
                                        let _e1568 = em;
                                        let _e1569 = em_g;
                                        let _e1572 = frame;
                                        let _e1577 = draw;
                                        cov_col = (_e1567 + (((_e1568 * _e1569) * (1.6f * _e1572.mat_water_shallow.w)) * _e1577.up.w));
                                    }
                                }
                            }
                        }
                        let _e1582 = cov_col;
                        let _e1583 = cov_eye_dist;
                        let _e1584 = cov_view;
                        let _e1586 = cov_up;
                        let _e1587 = cov_sun;
                        let _e1588 = apply_haze_dir(_e1582, _e1583, -(_e1584), _e1586, _e1587);
                        cov_col = _e1588;
                        let _e1589 = cov_col;
                        let _e1590 = out_rgb(_e1589);
                        let _e1591 = early_a2c_alpha;
                        out_color = vec4<f32>(_e1590.x, _e1590.y, _e1590.z, _e1591);
                        return;
                    }
                } else {
                    {
                        let _e1598 = flags;
                        if ((kWorldPassMode != 2i) && ((_e1598 & kFlagUnlitVertexColor) != 0u)) {
                            {
                                let _e1603 = flags;
                                if ((_e1603 & kFlagTextured) != 0u) {
                                    {
                                        let _e1607 = draw;
                                        up_led = normalize(_e1607.up.xyz);
                                        let _e1612 = draw;
                                        sun_led = normalize(_e1612.sun.xyz);
                                        let _e1617 = frame;
                                        t_led = max(_e1617.env_basis_x.w, 0f);
                                        let _e1623 = draw;
                                        mask_rep = clamp(_e1623.tint.z, 4f, 128f);
                                        let _e1630 = v_uv0_1;
                                        anim_uv = _e1630;
                                        let _e1634 = draw;
                                        if (_e1634.tint.w < 1.5f) {
                                            {
                                                let _e1643 = t_led;
                                                if (_e1643 < 1.5f) {
                                                    {
                                                        row_idx = 0i;
                                                        let _e1649 = t_led;
                                                        beat = (1f + (0.3f * exp((-(fract((_e1649 / 1.5f))) * 4f))));
                                                    }
                                                } else {
                                                    let _e1659 = t_led;
                                                    if (_e1659 < 3f) {
                                                        {
                                                            row_idx = 1i;
                                                            let _e1665 = t_led;
                                                            beat = (1f + (0.3f * exp((-(fract(((_e1665 - 1.5f) / 1.5f))) * 4f))));
                                                        }
                                                    } else {
                                                        let _e1677 = t_led;
                                                        if (_e1677 < 4f) {
                                                            {
                                                                row_idx = 2i;
                                                                let _e1683 = t_led;
                                                                beat = (1.05f + (0.38f * exp((-(fract(_e1683)) * 4.5f))));
                                                            }
                                                        } else {
                                                            let _e1691 = t_led;
                                                            if (_e1691 < 5f) {
                                                                {
                                                                    row_idx = 3i;
                                                                    let _e1697 = t_led;
                                                                    beat = (1.1f + (0.42f * exp((-(fract(_e1697)) * 4.5f))));
                                                                }
                                                            } else {
                                                                let _e1705 = t_led;
                                                                if (_e1705 < 6f) {
                                                                    {
                                                                        row_idx = 4i;
                                                                        let _e1711 = t_led;
                                                                        beat = (1.15f + (0.48f * exp((-(fract(_e1711)) * 4.5f))));
                                                                    }
                                                                } else {
                                                                    let _e1719 = t_led;
                                                                    if (_e1719 < 10.5f) {
                                                                        {
                                                                            let _e1723 = t_led;
                                                                            row_idx = (5i + i32(floor((fract((_e1723 * 2.5f)) * 2f))));
                                                                            let _e1734 = t_led;
                                                                            beat = (1.25f + (0.3f * sin((_e1734 * 15.707963f))));
                                                                        }
                                                                    } else {
                                                                        {
                                                                            row_idx = 7i;
                                                                            let _e1743 = t_led;
                                                                            beat = (0.95f + (0.08f * sin((_e1743 * 2.2f))));
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e1749 = v_uv0_1;
                                                let _e1751 = v_uv0_1;
                                                let _e1753 = row_idx;
                                                anim_uv = vec2<f32>(_e1749.x, fract((_e1751.y + (f32(_e1753) * 0.125f))));
                                                let _e1761 = beat;
                                                emissive_boost = (1.55f * _e1761);
                                            }
                                        } else {
                                            {
                                                let _e1763 = t_led;
                                                let _e1766 = floor((_e1763 * 0.75f));
                                                frame_idx = i32((_e1766 - (floor((_e1766 / 16f)) * 16f)));
                                                let _e1774 = frame_idx;
                                                col_i = (_e1774 % 8i);
                                                let _e1778 = frame_idx;
                                                row_i = (_e1778 / 8i);
                                                let _e1782 = v_uv0_1;
                                                let _e1784 = col_i;
                                                let _e1790 = v_uv0_1;
                                                let _e1792 = row_i;
                                                anim_uv = vec2<f32>(fract((_e1782.x + (f32(_e1784) * 0.125f))), fract((_e1790.y + (f32(_e1792) * 0.5f))));
                                                emissive_boost = 1.3f;
                                            }
                                        }
                                        let _e1800 = anim_uv;
                                        let _e1801 = textureSample(albedo_tex, albedo_smp, _e1800);
                                        led_rgb = _e1801.xyz;
                                        let _e1804 = flags;
                                        if ((_e1804 & kFlagVertexBlend) != 0u) {
                                            {
                                                let _e1808 = v_uv0_1;
                                                let _e1809 = mask_rep;
                                                let _e1811 = textureSample(layer_b_tex, layer_b_smp, (_e1808 * _e1809));
                                                mask_rgb = _e1811.xyz;
                                                let _e1814 = mask_rgb;
                                                mask_luma = clamp(dot(_e1814, vec3(0.3333f)), 0f, 1f);
                                                let _e1822 = led_rgb;
                                                let _e1825 = mask_luma;
                                                led_rgb = (_e1822 * mix(0.62f, 1.18f, _e1825));
                                            }
                                        }
                                        let _e1828 = led_rgb;
                                        let _e1829 = emissive_boost;
                                        let _e1831 = draw;
                                        led_col = ((_e1828 * _e1829) * _e1831.up.w);
                                        let _e1836 = led_col;
                                        let _e1837 = v_position_1;
                                        let _e1838 = up_led;
                                        let _e1839 = sun_led;
                                        let _e1840 = apply_haze(_e1836, _e1837, _e1838, _e1839);
                                        led_col = _e1840;
                                        let _e1841 = led_col;
                                        let _e1842 = out_rgb(_e1841);
                                        if kLinearOut {
                                            local_42 = 0f;
                                        } else {
                                            local_42 = 1f;
                                        }
                                        let _e1846 = local_42;
                                        out_color = vec4<f32>(_e1842.x, _e1842.y, _e1842.z, _e1846);
                                        return;
                                    }
                                } else {
                                    let _e1851 = draw;
                                    if (_e1851.params.w > 1.5f) {
                                        {
                                            let _e1856 = v_colour_1;
                                            t_lo = clamp(((_e1856.x - 0.17255f) / 0.58039f), 0f, 1f);
                                            let _e1870 = t_lo;
                                            g_expected = (0.57647f + (0.06667f * _e1870));
                                            let _e1874 = g_expected;
                                            let _e1875 = v_colour_1;
                                            t_hi = clamp(((_e1874 - _e1875.y) / 0.4902f), 0f, 1f);
                                            let _e1887 = t_lo;
                                            let _e1888 = t_hi;
                                            u_heat = (0.5f * (_e1887 + _e1888));
                                            let _e1912 = srgb_green;
                                            let _e1913 = srgb_yellow;
                                            let _e1916 = u_heat;
                                            srgb_col = mix(_e1912, _e1913, vec3(smoothstep(0f, 0.48f, _e1916)));
                                            let _e1921 = srgb_col;
                                            let _e1922 = srgb_orange;
                                            let _e1925 = u_heat;
                                            srgb_col = mix(_e1921, _e1922, vec3(smoothstep(0.46f, 0.76f, _e1925)));
                                            let _e1929 = srgb_col;
                                            let _e1930 = srgb_red;
                                            let _e1933 = u_heat;
                                            srgb_col = mix(_e1929, _e1930, vec3(smoothstep(0.72f, 1f, _e1933)));
                                            let _e1941 = v_uv0_1;
                                            au = abs(_e1941.x);
                                            let _e1945 = v_uv0_1;
                                            let _e1947 = au;
                                            let _e1948 = kChevronSweep;
                                            chev_s = (_e1945.y + (_e1947 * _e1948));
                                            let _e1952 = chev_s;
                                            let _e1953 = kChevronPitch;
                                            cell_u = (_e1952 / _e1953);
                                            let _e1956 = cell_u;
                                            phase = f32(fract(_e1956));
                                            let _e1960 = cell_u;
                                            let _e1961 = fwidth(_e1960);
                                            aa_s = max(_e1961, 0.012f);
                                            let _e1965 = v_uv0_1;
                                            let _e1967 = fwidth(_e1965.x);
                                            aa_u = f32(max(_e1967, 0.014f));
                                            let _e1974 = aa_u;
                                            let _e1977 = aa_u;
                                            let _e1979 = au;
                                            lat_ribbon = (1f - smoothstep((0.6f - _e1974), (0.96f + _e1977), _e1979));
                                            let _e1986 = au;
                                            spine_soft = (1f - smoothstep(0f, 0.72f, _e1986));
                                            let _e1991 = aa_u;
                                            let _e1994 = au;
                                            let _e1999 = aa_u;
                                            let _e2001 = au;
                                            edge_frame = (smoothstep((0.76f - _e1991), 0.88f, _e1994) * (1f - smoothstep(0.9f, (0.98f + _e1999), _e2001)));
                                            let _e2006 = au;
                                            wing_taper = (_e2006 * 0.055f);
                                            let _e2011 = wing_taper;
                                            let _e2013 = aa_s;
                                            let _e2018 = wing_taper;
                                            let _e2020 = aa_s;
                                            let _e2024 = phase;
                                            back_edge = smoothstep(((0.46f + _e2011) - (_e2013 * 0.85f)), ((0.51f + _e2018) + (_e2020 * 0.85f)), _e2024);
                                            let _e2029 = aa_s;
                                            let _e2034 = aa_s;
                                            let _e2038 = phase;
                                            front_edge = (1f - smoothstep((0.84f - (_e2029 * 0.85f)), (0.89f + (_e2034 * 0.85f)), _e2038));
                                            let _e2042 = back_edge;
                                            let _e2043 = front_edge;
                                            chev_raw = (_e2042 * _e2043);
                                            let _e2048 = aa_s;
                                            far_filter = smoothstep(0.18f, 0.48f, _e2048);
                                            let _e2051 = chev_raw;
                                            let _e2053 = far_filter;
                                            chev_mask = mix(_e2051, 0.38f, _e2053);
                                            let _e2058 = aa_u;
                                            let _e2061 = aa_u;
                                            let _e2063 = au;
                                            chev_lat = (1f - smoothstep((0.74f - _e2058), (0.94f + _e2061), _e2063));
                                            let _e2067 = chev_mask;
                                            let _e2068 = chev_lat;
                                            chev = (_e2067 * _e2068);
                                            let _e2073 = phase;
                                            let _e2075 = front_edge;
                                            let _e2078 = far_filter;
                                            let _e2081 = chev_lat;
                                            lead_rim = (((smoothstep(0.68f, 0.85f, _e2073) * _e2075) * (1f - _e2078)) * _e2081);
                                            let _e2084 = lead_rim;
                                            let _e2087 = chev;
                                            let _e2091 = spine_soft;
                                            highlight = clamp((((_e2084 * 0.42f) + (_e2087 * 0.18f)) + (_e2091 * 0.1f)), 0f, 0.55f);
                                            let _e2099 = srgb_col;
                                            let _e2100 = srgb_col;
                                            let _e2109 = highlight;
                                            srgb_lit = mix(_e2099, min((_e2100 + vec3<f32>(0.18f, 0.18f, 0.16f)), vec3(1f)), vec3(_e2109));
                                            let _e2113 = srgb_lit;
                                            let _e2116 = edge_frame;
                                            srgb_lit = (_e2113 * (1f - (0.35f * _e2116)));
                                            let _e2120 = srgb_lit;
                                            lin_col = pow(max(_e2120, vec3(0f)), vec3(2.2f));
                                            let _e2128 = frame;
                                            night_k = clamp(_e2128.sky_color.w, 0f, 1f);
                                            let _e2137 = night_k;
                                            tod_gain = mix(2.15f, 0.92f, _e2137);
                                            let _e2144 = u_heat;
                                            brake_presence = mix(1f, 1.18f, smoothstep(0.45f, 0.9f, _e2144));
                                            let _e2148 = lat_ribbon;
                                            let _e2151 = spine_soft;
                                            let _e2155 = edge_frame;
                                            ribbon_a = ((_e2148 * (0.34f + (0.12f * _e2151))) + (_e2155 * 0.22f));
                                            let _e2160 = chev;
                                            chev_a = (_e2160 * 0.56f);
                                            let _e2164 = ribbon_a;
                                            let _e2165 = chev_a;
                                            let _e2167 = brake_presence;
                                            shape_a = clamp(((_e2164 + _e2165) * _e2167), 0f, 0.9f);
                                            let _e2173 = shape_a;
                                            let _e2174 = v_colour_1;
                                            a_3 = (_e2173 * _e2174.w);
                                            let _e2178 = a_3;
                                            if (_e2178 > 0.004f) {
                                                let _e2181 = lin_col;
                                                let _e2182 = draw;
                                                let _e2186 = tod_gain;
                                                let _e2188 = out_rgb(((_e2181 * _e2182.up.w) * _e2186));
                                                local_43 = _e2188;
                                            } else {
                                                local_43 = vec3(0f);
                                            }
                                            let _e2192 = local_43;
                                            encoded = _e2192;
                                            let _e2194 = encoded;
                                            let _e2195 = a_3;
                                            let _e2196 = (_e2194 * _e2195);
                                            let _e2197 = a_3;
                                            out_color = vec4<f32>(_e2196.x, _e2196.y, _e2196.z, _e2197);
                                            return;
                                        }
                                    } else {
                                        {
                                            let _e2202 = v_colour_1;
                                            c_12 = pow(_e2202.xyz, vec3(2.2f));
                                            let _e2208 = c_12;
                                            let _e2209 = draw;
                                            let _e2213 = out_rgb((_e2208 * _e2209.up.w));
                                            encoded_1 = _e2213;
                                            let _e2215 = v_colour_1;
                                            a_4 = _e2215.w;
                                            let _e2218 = encoded_1;
                                            let _e2219 = a_4;
                                            let _e2220 = (_e2218 * _e2219);
                                            let _e2221 = a_4;
                                            out_color = vec4<f32>(_e2220.x, _e2220.y, _e2220.z, _e2221);
                                            return;
                                        }
                                    }
                                }
                            }
                        } else {
                            {
                                let _e2226 = draw;
                                up_10 = normalize(_e2226.up.xyz);
                                let _e2231 = draw;
                                sun_8 = normalize(_e2231.sun.xyz);
                                let _e2236 = frame;
                                let _e2239 = v_position_1;
                                to_eye = (_e2236.eye.xyz - _e2239);
                                let _e2242 = to_eye;
                                eye_dist = length(_e2242);
                                let _e2245 = to_eye;
                                let _e2246 = eye_dist;
                                view = vec3<f32>((_e2245 / vec3(max(_e2246, 0.0001f))));
                                let _e2254 = v_normal_1;
                                let _e2255 = v_normal_1;
                                if (dot(_e2254, _e2255) > 0.00000001f) {
                                    {
                                        let _e2259 = v_normal_1;
                                        n_geom = normalize(_e2259);
                                    }
                                } else {
                                    {
                                        let _e2261 = dp1_quad;
                                        let _e2262 = dp2_quad;
                                        fn_ = cross(_e2261, _e2262);
                                        let _e2265 = fn_;
                                        let _e2266 = fn_;
                                        if (dot(_e2265, _e2266) > 0.0000000001f) {
                                            let _e2270 = fn_;
                                            local_44 = vec3<f32>(normalize(_e2270));
                                        } else {
                                            let _e2273 = up_10;
                                            local_44 = _e2273;
                                        }
                                        let _e2275 = local_44;
                                        n_geom = _e2275;
                                    }
                                }
                                let _e2276 = blend_2;
                                let _e2278 = flags;
                                let _e2283 = flags;
                                let _e2288 = n_geom;
                                let _e2289 = view;
                                if ((((_e2276 == kCoverage) || ((_e2278 & kFlagAnimFlag) != 0u)) && ((_e2283 & kFlagBillboard) == 0u)) && (dot(_e2288, _e2289) < 0f)) {
                                    {
                                        let _e2294 = n_geom;
                                        n_geom = -(_e2294);
                                    }
                                }
                                let _e2296 = frame;
                                if (_e2296.sun_color.w >= 0f) {
                                    let _e2301 = frame;
                                    local_45 = _e2301.sun_color.xyz;
                                } else {
                                    local_45 = kSunColour;
                                }
                                let _e2305 = local_45;
                                sun_col = _e2305;
                                let _e2307 = frame;
                                if (_e2307.sun_color.w >= 0f) {
                                    let _e2312 = frame;
                                    local_46 = _e2312.sky_color.xyz;
                                } else {
                                    local_46 = kSkyColour;
                                }
                                let _e2316 = local_46;
                                sky_col = _e2316;
                                let _e2318 = frame;
                                if (_e2318.sun_color.w >= 0f) {
                                    let _e2323 = frame;
                                    local_47 = _e2323.ground_color.xyz;
                                } else {
                                    local_47 = kGroundColour;
                                }
                                let _e2327 = local_47;
                                gnd_col = _e2327;
                                let _e2329 = frame;
                                if (_e2329.track_light_color.w > 0.5f) {
                                    let _e2334 = sun_col;
                                    let _e2335 = frame;
                                    sun_col = (_e2334 * _e2335.track_light_color.xyz);
                                }
                                let _e2339 = frame;
                                if (_e2339.track_dark_color.w > 0.001f) {
                                    {
                                        let _e2344 = gnd_col;
                                        let _e2345 = frame;
                                        let _e2348 = frame;
                                        gnd_col = mix(_e2344, _e2345.track_dark_color.xyz, vec3(clamp(_e2348.track_dark_color.w, 0f, 1f)));
                                    }
                                }
                                let _e2356 = frame;
                                if (_e2356.sun_color.w >= 0f) {
                                    let _e2361 = frame;
                                    local_48 = clamp(_e2361.sun_color.w, 0f, 1f);
                                } else {
                                    let _e2367 = frame;
                                    local_48 = clamp(_e2367.shadow.z, 0f, 1f);
                                }
                                let _e2374 = local_48;
                                shadow_scale = _e2374;
                                let _e2378 = flags;
                                if ((kWorldPassMode == 3i) && ((_e2378 & kFlagWater) != 0u)) {
                                    {
                                        let _e2383 = frame;
                                        t_sec = _e2383.env_basis_x.w;
                                        let _e2387 = v_uv2_1;
                                        wp = _e2387;
                                        let _e2389 = frame;
                                        t_x = normalize(_e2389.env_basis_x.xyz);
                                        let _e2394 = frame;
                                        t_z = normalize(_e2394.env_basis_z.xyz);
                                        let _e2399 = t_x;
                                        let _e2400 = n_geom;
                                        let _e2401 = t_x;
                                        let _e2402 = n_geom;
                                        t_proj = (_e2399 - (_e2400 * dot(_e2401, _e2402)));
                                        let _e2407 = t_proj;
                                        let _e2408 = t_proj;
                                        if (dot(_e2407, _e2408) > 0.0001f) {
                                            let _e2412 = t_proj;
                                            local_49 = normalize(_e2412);
                                        } else {
                                            let _e2414 = t_z;
                                            local_49 = _e2414;
                                        }
                                        let _e2416 = local_49;
                                        t_hat = _e2416;
                                        let _e2418 = n_geom;
                                        let _e2419 = t_hat;
                                        b_hat = normalize(cross(_e2418, _e2419));
                                        let _e2423 = uv0_dx_quad;
                                        let _e2425 = uv0_dy_quad;
                                        has_authored_flow_uv = ((length(_e2423) + length(_e2425)) > 0.00001f);
                                        let _e2431 = n_geom;
                                        nw = _e2431;
                                        let _e2433 = flags;
                                        if ((_e2433 & kFlagNormalMap) != 0u) {
                                            {
                                                let _e2439 = has_authored_flow_uv;
                                                if _e2439 {
                                                    {
                                                        let _e2440 = v_uv0_1;
                                                        let _e2443 = t_sec;
                                                        wuv_a = ((_e2440 * 50f) + (_e2443 * vec2<f32>(0.1f, 0.01f)));
                                                        let _e2449 = v_uv0_1;
                                                        let _e2452 = t_sec;
                                                        wuv_b = ((_e2449 * 30f) + (_e2452 * vec2<f32>(0.1f, 0.015f)));
                                                    }
                                                } else {
                                                    {
                                                        let _e2458 = wp;
                                                        let _e2461 = t_sec;
                                                        wuv_a = ((_e2458 * 0.145f) + (_e2461 * vec2<f32>(0.1f, 0.01f)));
                                                        let _e2467 = wp;
                                                        let _e2470 = t_sec;
                                                        wuv_b = ((_e2467 * 0.09f) + (_e2470 * vec2<f32>(0.1f, 0.015f)));
                                                    }
                                                }
                                                let _e2476 = wuv_a;
                                                let _e2477 = textureSample(normal_map_tex, normal_map_smp, _e2476);
                                                na = _e2477.xy;
                                                let _e2480 = flags;
                                                if ((_e2480 & kFlagWaterNormalB) != 0u) {
                                                    let _e2484 = wuv_b;
                                                    let _e2485 = textureSample(layer_b_tex, layer_b_smp, _e2484);
                                                    local_50 = _e2485.xy;
                                                } else {
                                                    let _e2487 = wuv_b;
                                                    let _e2488 = textureSample(normal_map_tex, normal_map_smp, _e2487);
                                                    local_50 = _e2488.xy;
                                                }
                                                let _e2491 = local_50;
                                                nb = _e2491;
                                                let _e2493 = nb;
                                                let _e2494 = na;
                                                let _e2495 = water_overlay(_e2493, _e2494);
                                                nm = _e2495;
                                                let _e2498 = nm;
                                                t_xy = ((2f * _e2498) - vec2(1f));
                                                let _e2505 = t_xy;
                                                let _e2506 = t_xy;
                                                t_zn = sqrt(max((1f - dot(_e2505, _e2506)), 0f));
                                                let _e2513 = t_hat;
                                                let _e2515 = t_xy;
                                                let _e2518 = b_hat;
                                                let _e2519 = t_xy;
                                                let _e2523 = n_geom;
                                                let _e2524 = t_zn;
                                                n_ts = normalize((((-(_e2513) * _e2515.x) + (_e2518 * _e2519.y)) + (_e2523 * _e2524)));
                                                let _e2529 = n_geom;
                                                let _e2530 = n_ts;
                                                nw = normalize(mix(_e2529, _e2530, vec3(0.1f)));
                                            }
                                        } else {
                                            {
                                                let _e2535 = wp;
                                                let _e2540 = t_sec;
                                                s0_ = (dot(_e2535, vec2<f32>(0.82f, 0.28f)) - (_e2540 * 1.25f));
                                                let _e2545 = wp;
                                                let _e2551 = t_sec;
                                                s1_ = (dot(_e2545, vec2<f32>(-0.44f, 1.18f)) - (_e2551 * 1.65f));
                                                let _e2557 = s0_;
                                                let _e2563 = s1_;
                                                let _e2570 = s0_;
                                                let _e2576 = s1_;
                                                grad = vec2<f32>((((0.82f * cos(_e2557)) * 0.08f) - ((0.44f * cos(_e2563)) * 0.06f)), (((0.28f * cos(_e2570)) * 0.08f) + ((1.18f * cos(_e2576)) * 0.06f)));
                                                let _e2584 = n_geom;
                                                let _e2585 = t_hat;
                                                let _e2586 = grad;
                                                let _e2589 = b_hat;
                                                let _e2590 = grad;
                                                nw = normalize((_e2584 + ((_e2585 * _e2586.x) + (_e2589 * _e2590.y))));
                                            }
                                        }
                                        let _e2598 = view;
                                        let _e2599 = nw;
                                        fresnel = clamp((0.6f * (1f - abs(dot(_e2598, _e2599)))), 0f, 1f);
                                        let _e2608 = view;
                                        let _e2610 = nw;
                                        r_dir = reflect(-(_e2608), _e2610);
                                        let _e2613 = r_dir;
                                        let _e2614 = up_10;
                                        r_up = dot(_e2613, _e2614);
                                        let _e2617 = r_up;
                                        if (_e2617 < 0.02f) {
                                            {
                                                let _e2620 = r_dir;
                                                let _e2621 = up_10;
                                                let _e2623 = r_up;
                                                r_dir = normalize((_e2620 + (_e2621 * (0.02f - _e2623))));
                                            }
                                        }
                                        let _e2628 = frame;
                                        if (_e2628.shadow_far_bias.z > 0.5f) {
                                            let _e2633 = r_dir;
                                            let _e2634 = render_to_game_dir(_e2633);
                                            let _e2636 = textureSampleLevel(environment_tex, environment_smp, _e2634, 0.25f);
                                            let _e2639 = sanitize_hdr(_e2636.xyz, 32f);
                                            local_51 = _e2639;
                                        } else {
                                            let _e2640 = r_dir;
                                            let _e2641 = up_10;
                                            let _e2642 = sun_8;
                                            let _e2643 = sky_colour(_e2640, _e2641, _e2642);
                                            let _e2645 = sanitize_hdr(_e2643, 32f);
                                            local_51 = _e2645;
                                        }
                                        let _e2647 = local_51;
                                        refl = _e2647;
                                        let _e2650 = sky_col;
                                        let _e2653 = gnd_col;
                                        amb_w = ((0.7f * _e2650) + (0.3f * _e2653));
                                        let _e2657 = amb_w;
                                        let _e2658 = sun_col;
                                        e_lit = clamp((_e2657 + _e2658), vec3(0f), vec3(1f));
                                        let _e2666 = frame;
                                        if (_e2666.mat_water_deep.w > 0.5f) {
                                            let _e2671 = frame;
                                            local_52 = _e2671.mat_water_deep.xyz;
                                        } else {
                                            local_52 = vec3<f32>(0.00121f, 0.00121f, 0.00182f);
                                        }
                                        let _e2679 = local_52;
                                        c_deep = _e2679;
                                        let _e2681 = frame;
                                        if (_e2681.mat_water_deep.w > 0.5f) {
                                            let _e2686 = frame;
                                            local_53 = _e2686.mat_water_shallow.xyz;
                                        } else {
                                            local_53 = vec3<f32>(0.04971f, 0.05448f, 0.0648f);
                                        }
                                        let _e2694 = local_53;
                                        c_shallow = _e2694;
                                        let _e2696 = c_deep;
                                        let _e2697 = c_shallow;
                                        let _e2698 = fresnel;
                                        c_body = mix(_e2696, _e2697, vec3(_e2698));
                                        let _e2702 = e_lit;
                                        let _e2703 = c_body;
                                        let _e2704 = refl;
                                        let _e2705 = fresnel;
                                        c_base = (_e2702 * (_e2703 + ((_e2704 * _e2705) * 0.9f)));
                                        let _e2715 = up_10;
                                        let _e2716 = sun_8;
                                        sun_above = smoothstep(-0.04f, 0.14f, dot(_e2715, _e2716));
                                        let _e2720 = view;
                                        let _e2721 = sun_8;
                                        let _e2722 = safe_half_vec(_e2720, _e2721);
                                        h_w = _e2722;
                                        let _e2724 = nw;
                                        let _e2725 = h_w;
                                        nh_3 = clamp(dot(_e2724, _e2725), 0f, 1f);
                                        let _e2731 = shadow_scale;
                                        if (_e2731 > 0.001f) {
                                            let _e2735 = v_position_1;
                                            let _e2736 = n_geom;
                                            let _e2737 = sun_shadow_pcf(_e2735, _e2736);
                                            let _e2738 = shadow_scale;
                                            local_54 = mix(1f, _e2737, _e2738);
                                        } else {
                                            local_54 = 1f;
                                        }
                                        let _e2742 = local_54;
                                        shade_w = _e2742;
                                        let _e2744 = sun_col;
                                        let _e2745 = nh_3;
                                        let _e2747 = safe_spec_pow_hp(_e2745, 1300f);
                                        let _e2751 = fresnel;
                                        let _e2756 = shade_w;
                                        let _e2758 = sun_above;
                                        spec_col = ((((_e2744 * f32(_e2747)) * ((0.2f * _e2751) * 8f)) * _e2756) * _e2758);
                                        let _e2761 = c_base;
                                        let _e2762 = spec_col;
                                        w_col = (_e2761 + _e2762);
                                        if kMobileFast {
                                            local_55 = 4i;
                                        } else {
                                            local_55 = 24i;
                                        }
                                        let _e2768 = local_55;
                                        hl_cap_w = _e2768;
                                        let _e2770 = headlights;
                                        let _e2776 = hl_cap_w;
                                        hl_count_w = min(i32((_e2770.count_night.x + 0.5f)), _e2776);
                                        let _e2779 = headlights;
                                        hl_night_w = _e2779.count_night.y;
                                        let _e2784 = hl_count_w;
                                        let _e2788 = hl_night_w;
                                        if kMobileFast {
                                            local_56 = 0.02f;
                                        } else {
                                            local_56 = 0.004f;
                                        }
                                        let _e2792 = local_56;
                                        let _e2796 = eye_dist;
                                        if (((!(kEnvProbe) && (_e2784 > 0i)) && (_e2788 > _e2792)) && (!(kMobileFast) || (_e2796 < 110f))) {
                                            {
                                                loop {
                                                    let _e2806 = i_5;
                                                    let _e2807 = hl_count_w;
                                                    if !((_e2806 < _e2807)) {
                                                        break;
                                                    }
                                                    {
                                                        let _e2813 = i_5;
                                                        let _e2816 = headlights.beams[_e2813];
                                                        origin_1 = _e2816.origin_range.xyz;
                                                        let _e2820 = i_5;
                                                        let _e2823 = headlights.beams[_e2820];
                                                        range_1 = _e2823.origin_range.w;
                                                        let _e2827 = v_position_1;
                                                        let _e2828 = origin_1;
                                                        to_p_1 = (_e2827 - _e2828);
                                                        let _e2831 = to_p_1;
                                                        let _e2832 = to_p_1;
                                                        d2_1 = dot(_e2831, _e2832);
                                                        let _e2835 = d2_1;
                                                        let _e2836 = range_1;
                                                        let _e2837 = range_1;
                                                        let _e2840 = d2_1;
                                                        if ((_e2835 >= (_e2836 * _e2837)) || (_e2840 < 0.04f)) {
                                                            continue;
                                                        }
                                                        let _e2844 = i_5;
                                                        let _e2847 = headlights.beams[_e2844];
                                                        bdir = _e2847.dir_power.xyz;
                                                        let _e2851 = to_p_1;
                                                        let _e2852 = bdir;
                                                        if (dot(_e2851, _e2852) <= 0.15f) {
                                                            continue;
                                                        }
                                                        let _e2856 = i_5;
                                                        let _e2859 = headlights.beams[_e2856];
                                                        let _e2861 = v_position_1;
                                                        c_13 = (_e2859.proj * vec4<f32>(_e2861.x, _e2861.y, _e2861.z, 1f));
                                                        let _e2869 = c_13;
                                                        if (_e2869.w <= 0.05f) {
                                                            continue;
                                                        }
                                                        let _e2873 = c_13;
                                                        let _e2875 = c_13;
                                                        buv_1 = (((_e2873.xy / vec2(_e2875.w)) * 0.5f) + vec2(0.5f));
                                                        let _e2885 = buv_1;
                                                        let _e2889 = buv_1;
                                                        let _e2894 = buv_1;
                                                        let _e2899 = buv_1;
                                                        if ((((_e2885.x <= 0f) || (_e2889.x >= 1f)) || (_e2894.y <= 0f)) || (_e2899.y >= 1f)) {
                                                            continue;
                                                        }
                                                        let _e2904 = buv_1;
                                                        let _e2905 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e2904);
                                                        ck_1 = _e2905;
                                                        let _e2907 = ck_1;
                                                        let _e2909 = ck_1;
                                                        let _e2912 = ck_1;
                                                        let _e2915 = ck_1;
                                                        pattern = (max(max(_e2907.x, _e2909.y), _e2912.z) * max(_e2915.w, 0.25f));
                                                        let _e2921 = d2_1;
                                                        dist_1 = sqrt(_e2921);
                                                        let _e2925 = dist_1;
                                                        let _e2926 = range_1;
                                                        att_1 = pow(clamp((1f - (_e2925 / _e2926)), 0f, 1f), 1.35f);
                                                        let _e2937 = buv_1;
                                                        let _e2943 = buv_1;
                                                        let _e2950 = buv_1;
                                                        let _e2957 = buv_1;
                                                        edge_1 = (((smoothstep(0f, 0.08f, _e2937.x) * (1f - smoothstep(0.92f, 1f, _e2943.x))) * smoothstep(0f, 0.08f, _e2950.y)) * (1f - smoothstep(0.92f, 1f, _e2957.y)));
                                                        let _e2963 = to_p_1;
                                                        let _e2965 = dist_1;
                                                        l_w = vec3<f32>((-(_e2963) / vec3(_e2965)));
                                                        let _e2970 = nw;
                                                        let _e2971 = l_w;
                                                        nl_hl_1 = max(dot(_e2970, _e2971), 0f);
                                                        let _e2979 = n_geom;
                                                        let _e2980 = l_w;
                                                        let _e2985 = nl_hl_1;
                                                        facing_1 = (smoothstep(-0.05f, 0.02f, dot(_e2979, _e2980)) * mix(0.28f, 1f, _e2985));
                                                        let _e2989 = view;
                                                        let _e2990 = l_w;
                                                        let _e2991 = safe_half_vec(_e2989, _e2990);
                                                        h_hl = _e2991;
                                                        let _e2993 = nw;
                                                        let _e2994 = h_hl;
                                                        let _e2997 = safe_spec_pow(dot(_e2993, _e2994), 48f);
                                                        spec_hl = (f32(_e2997) * 0.65f);
                                                        let _e3002 = i_5;
                                                        let _e3005 = headlights.beams[_e3002];
                                                        let _e3008 = pattern;
                                                        let _e3009 = att_1;
                                                        let _e3011 = edge_1;
                                                        let _e3013 = i_5;
                                                        let _e3016 = headlights.beams[_e3013];
                                                        beam_c = (_e3005.color.xyz * (((_e3008 * _e3009) * _e3011) * _e3016.dir_power.w));
                                                        let _e3022 = hl_w_sum;
                                                        let _e3023 = beam_c;
                                                        let _e3028 = facing_1;
                                                        let _e3030 = spec_hl;
                                                        let _e3034 = fresnel;
                                                        hl_w_sum = (_e3022 + (_e3023 * ((vec3<f32>(0.08f, 0.14f, 0.15f) * _e3028) + (vec3(_e3030) * (0.35f + (0.65f * _e3034))))));
                                                    }
                                                    continuing {
                                                        let _e2810 = i_5;
                                                        i_5 = (_e2810 + 1i);
                                                    }
                                                }
                                                let _e3041 = w_col;
                                                let _e3042 = hl_w_sum;
                                                let _e3043 = hl_night_w;
                                                w_col = (_e3041 + (_e3042 * _e3043));
                                            }
                                        }
                                        let _e3046 = w_col;
                                        let _e3047 = draw;
                                        w_col = (_e3046 * _e3047.up.w);
                                        let _e3051 = w_col;
                                        let _e3052 = v_position_1;
                                        let _e3053 = up_10;
                                        let _e3054 = sun_8;
                                        let _e3055 = apply_haze(_e3051, _e3052, _e3053, _e3054);
                                        w_col = _e3055;
                                        let _e3056 = w_col;
                                        let _e3057 = out_rgb(_e3056);
                                        w_enc = _e3057;
                                        let _e3059 = has_authored_flow_uv;
                                        let _e3061 = v_colour_1;
                                        let _e3066 = v_colour_1;
                                        let _e3071 = v_colour_1;
                                        let _e3076 = v_colour_1;
                                        is_fallback_water = ((((!(_e3059) && (_e3061.x > 0.995f)) && (_e3066.y > 0.995f)) && (_e3071.z > 0.995f)) && (_e3076.w > 0.995f));
                                        let _e3082 = is_fallback_water;
                                        if _e3082 {
                                            local_57 = 0.72f;
                                        } else {
                                            let _e3084 = v_colour_1;
                                            local_57 = clamp(_e3084.y, 0f, 1f);
                                        }
                                        let _e3090 = local_57;
                                        base_opac = _e3090;
                                        let _e3092 = base_opac;
                                        let _e3094 = fresnel;
                                        wa = clamp(mix(_e3092, 1f, _e3094), 0f, 1f);
                                        let _e3100 = blend_2;
                                        let _e3102 = wa;
                                        if ((_e3100 == kAlpha) && (_e3102 < 0.004f)) {
                                            discard;
                                        }
                                        let _e3106 = blend_2;
                                        if (_e3106 == kAlpha) {
                                            let _e3108 = w_enc;
                                            let _e3109 = wa;
                                            let _e3110 = (_e3108 * _e3109);
                                            let _e3111 = wa;
                                            local_58 = vec4<f32>(_e3110.x, _e3110.y, _e3110.z, _e3111);
                                        } else {
                                            let _e3116 = w_enc;
                                            local_58 = vec4<f32>(_e3116.x, _e3116.y, _e3116.z, 1f);
                                        }
                                        let _e3123 = local_58;
                                        out_color = _e3123;
                                        return;
                                    }
                                } else {
                                    {
                                        let _e3141 = v_uv0_1;
                                        let _e3142 = draw;
                                        uv_b_saved = (_e3141 * _e3142.tint.zw);
                                        let _e3158 = flags;
                                        if ((_e3158 & kFlagTextured) != 0u) {
                                            {
                                                let _e3169 = frame;
                                                hex_global = ((((kEnableHexTiling && (kWorldPassMode != 2i)) && !(kEnvProbe)) && !(kMobileFast)) && (_e3169.shadow_bias.z > 0.5f));
                                                let _e3176 = hex_global;
                                                let _e3177 = flags;
                                                let _e3185 = flags;
                                                if ((_e3176 && ((_e3177 & 12u) != 0u)) && ((_e3185 & 1048608u) == 0u)) {
                                                    {
                                                        let _e3195 = n_geom;
                                                        let _e3196 = up_10;
                                                        ny_w = smoothstep(0.72f, 0.84f, abs(dot(_e3195, _e3196)));
                                                        let _e3204 = eye_dist;
                                                        dist_w = (1f - smoothstep(180f, 220f, f32(_e3204)));
                                                        let _e3209 = ny_w;
                                                        let _e3210 = dist_w;
                                                        hex_blend = (_e3209 * _e3210);
                                                    }
                                                }
                                                let _e3212 = hex_blend;
                                                use_hex = (_e3212 > 0.001f);
                                                let _e3215 = v_uv0_1;
                                                let _e3216 = draw;
                                                uv_a = (_e3215 * _e3216.tint.xy);
                                                let _e3221 = hex_global;
                                                if _e3221 {
                                                    {
                                                        let _e3222 = uv0_dx_quad;
                                                        let _e3223 = draw;
                                                        uv_a_dx = (_e3222 * _e3223.tint.xy);
                                                        let _e3228 = uv0_dy_quad;
                                                        let _e3229 = draw;
                                                        uv_a_dy = (_e3228 * _e3229.tint.xy);
                                                        let _e3234 = use_hex;
                                                        if _e3234 {
                                                            {
                                                                loop {
                                                                    {
                                                                        let _e3236 = uv_a;
                                                                        let _e3239 = hex_tile_setup(_e3236, (&_bw));
                                                                        hex_a = _e3239;
                                                                        let _e3240 = hex_a;
                                                                        let _e3242 = hex_a;
                                                                        let _e3244 = uv_a_dx;
                                                                        let _e3245 = hex_rot_v(_e3242.cs1_, _e3244);
                                                                        let _e3246 = hex_a;
                                                                        let _e3248 = uv_a_dy;
                                                                        let _e3249 = hex_rot_v(_e3246.cs1_, _e3248);
                                                                        let _e3250 = textureSampleGrad(albedo_tex, albedo_smp, _e3240.uv1_, _e3245, _e3249);
                                                                        _c1_ = _e3250;
                                                                        let _e3252 = hex_a;
                                                                        let _e3254 = hex_a;
                                                                        let _e3256 = uv_a_dx;
                                                                        let _e3257 = hex_rot_v(_e3254.cs2_, _e3256);
                                                                        let _e3258 = hex_a;
                                                                        let _e3260 = uv_a_dy;
                                                                        let _e3261 = hex_rot_v(_e3258.cs2_, _e3260);
                                                                        let _e3262 = textureSampleGrad(albedo_tex, albedo_smp, _e3252.uv2_, _e3257, _e3261);
                                                                        _c2_ = _e3262;
                                                                        let _e3264 = hex_a;
                                                                        let _e3266 = hex_a;
                                                                        let _e3268 = uv_a_dx;
                                                                        let _e3269 = hex_rot_v(_e3266.cs3_, _e3268);
                                                                        let _e3270 = hex_a;
                                                                        let _e3272 = uv_a_dy;
                                                                        let _e3273 = hex_rot_v(_e3270.cs3_, _e3272);
                                                                        let _e3274 = textureSampleGrad(albedo_tex, albedo_smp, _e3264.uv3_, _e3269, _e3273);
                                                                        _c3_ = _e3274;
                                                                        let _e3276 = _c1_;
                                                                        let _e3277 = _c2_;
                                                                        let _e3278 = _c3_;
                                                                        let _e3279 = _bw;
                                                                        let _e3280 = hex_tile_weights(_e3276, _e3277, _e3278, _e3279);
                                                                        hex_w_a = _e3280;
                                                                        let _e3281 = _c1_;
                                                                        let _e3282 = hex_w_a;
                                                                        let _e3285 = _c2_;
                                                                        let _e3286 = hex_w_a;
                                                                        let _e3290 = _c3_;
                                                                        let _e3291 = hex_w_a;
                                                                        t_1 = (((_e3281 * _e3282.x) + (_e3285 * _e3286.y)) + (_e3290 * _e3291.z));
                                                                    }
                                                                    if true {
                                                                        break;
                                                                    }
                                                                }
                                                                let _e3297 = hex_blend;
                                                                if (_e3297 < 0.999f) {
                                                                    {
                                                                        let _e3300 = uv_a;
                                                                        let _e3301 = uv_a_dx;
                                                                        let _e3302 = uv_a_dy;
                                                                        let _e3303 = textureSampleGrad(albedo_tex, albedo_smp, _e3300, _e3301, _e3302);
                                                                        let _e3304 = t_1;
                                                                        let _e3305 = hex_blend;
                                                                        t_1 = mix(_e3303, _e3304, vec4(_e3305));
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e3308 = uv_a;
                                                                let _e3309 = uv_a_dx;
                                                                let _e3310 = uv_a_dy;
                                                                let _e3311 = textureSampleGrad(albedo_tex, albedo_smp, _e3308, _e3309, _e3310);
                                                                t_1 = _e3311;
                                                            }
                                                        }
                                                    }
                                                } else {
                                                    {
                                                        let _e3314 = have_early_cutout;
                                                        if ((kWorldPassMode == 2i) && _e3314) {
                                                            let _e3316 = early_cutout_t;
                                                            local_59 = _e3316;
                                                        } else {
                                                            let _e3317 = uv_a;
                                                            let _e3318 = textureSample(albedo_tex, albedo_smp, _e3317);
                                                            local_59 = _e3318;
                                                        }
                                                        let _e3320 = local_59;
                                                        t_1 = _e3320;
                                                    }
                                                }
                                                let _e3323 = flags;
                                                if ((kWorldPassMode != 2i) && ((_e3323 & 12u) != 0u)) {
                                                    {
                                                        let _e3331 = v_uv0_1;
                                                        let _e3332 = draw;
                                                        uv_b = (_e3331 * _e3332.tint.zw);
                                                        let _e3337 = uv_b;
                                                        uv_b_saved = _e3337;
                                                        let _e3339 = hex_global;
                                                        if _e3339 {
                                                            {
                                                                let _e3340 = uv0_dx_quad;
                                                                let _e3341 = draw;
                                                                uv_b_dx = (_e3340 * _e3341.tint.zw);
                                                                let _e3346 = uv0_dy_quad;
                                                                let _e3347 = draw;
                                                                uv_b_dy = (_e3346 * _e3347.tint.zw);
                                                                let _e3352 = use_hex;
                                                                if _e3352 {
                                                                    {
                                                                        loop {
                                                                            {
                                                                                let _e3354 = uv_b;
                                                                                let _e3357 = hex_tile_setup(_e3354, (&_bw_1));
                                                                                hex_b = _e3357;
                                                                                let _e3358 = hex_b;
                                                                                let _e3360 = hex_b;
                                                                                let _e3362 = uv_b_dx;
                                                                                let _e3363 = hex_rot_v(_e3360.cs1_, _e3362);
                                                                                let _e3364 = hex_b;
                                                                                let _e3366 = uv_b_dy;
                                                                                let _e3367 = hex_rot_v(_e3364.cs1_, _e3366);
                                                                                let _e3368 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3358.uv1_, _e3363, _e3367);
                                                                                _c1_1 = _e3368;
                                                                                let _e3370 = hex_b;
                                                                                let _e3372 = hex_b;
                                                                                let _e3374 = uv_b_dx;
                                                                                let _e3375 = hex_rot_v(_e3372.cs2_, _e3374);
                                                                                let _e3376 = hex_b;
                                                                                let _e3378 = uv_b_dy;
                                                                                let _e3379 = hex_rot_v(_e3376.cs2_, _e3378);
                                                                                let _e3380 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3370.uv2_, _e3375, _e3379);
                                                                                _c2_1 = _e3380;
                                                                                let _e3382 = hex_b;
                                                                                let _e3384 = hex_b;
                                                                                let _e3386 = uv_b_dx;
                                                                                let _e3387 = hex_rot_v(_e3384.cs3_, _e3386);
                                                                                let _e3388 = hex_b;
                                                                                let _e3390 = uv_b_dy;
                                                                                let _e3391 = hex_rot_v(_e3388.cs3_, _e3390);
                                                                                let _e3392 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3382.uv3_, _e3387, _e3391);
                                                                                _c3_1 = _e3392;
                                                                                let _e3394 = _c1_1;
                                                                                let _e3395 = _c2_1;
                                                                                let _e3396 = _c3_1;
                                                                                let _e3397 = _bw_1;
                                                                                let _e3398 = hex_tile_weights(_e3394, _e3395, _e3396, _e3397);
                                                                                hex_w_b = _e3398;
                                                                                let _e3399 = _c1_1;
                                                                                let _e3400 = hex_w_b;
                                                                                let _e3403 = _c2_1;
                                                                                let _e3404 = hex_w_b;
                                                                                let _e3408 = _c3_1;
                                                                                let _e3409 = hex_w_b;
                                                                                b_2 = (((_e3399 * _e3400.x) + (_e3403 * _e3404.y)) + (_e3408 * _e3409.z));
                                                                            }
                                                                            if true {
                                                                                break;
                                                                            }
                                                                        }
                                                                        let _e3415 = hex_blend;
                                                                        if (_e3415 < 0.999f) {
                                                                            {
                                                                                let _e3418 = uv_b;
                                                                                let _e3419 = uv_b_dx;
                                                                                let _e3420 = uv_b_dy;
                                                                                let _e3421 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3418, _e3419, _e3420);
                                                                                let _e3422 = b_2;
                                                                                let _e3423 = hex_blend;
                                                                                b_2 = mix(_e3421, _e3422, vec4(_e3423));
                                                                            }
                                                                        }
                                                                    }
                                                                } else {
                                                                    {
                                                                        let _e3426 = uv_b;
                                                                        let _e3427 = uv_b_dx;
                                                                        let _e3428 = uv_b_dy;
                                                                        let _e3429 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3426, _e3427, _e3428);
                                                                        b_2 = _e3429;
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e3430 = uv_b;
                                                                let _e3431 = textureSample(layer_b_tex, layer_b_smp, _e3430);
                                                                b_2 = _e3431;
                                                            }
                                                        }
                                                        let _e3432 = flags;
                                                        if ((_e3432 & kFlagSplat) != 0u) {
                                                            {
                                                                let _e3436 = v_uv1_1;
                                                                let _e3437 = textureSample(splat_map_tex, splat_map_smp, _e3436);
                                                                sp = _e3437;
                                                                let _e3439 = sp;
                                                                layer_b_w = clamp(_e3439.x, 0f, 1f);
                                                                let _e3444 = t_1;
                                                                let _e3445 = b_2;
                                                                let _e3446 = layer_b_w;
                                                                t_1 = mix(_e3444, _e3445, vec4(_e3446));
                                                                let _e3449 = flags;
                                                                if ((_e3449 & kFlagLayerC) != 0u) {
                                                                    {
                                                                        let _e3453 = draw;
                                                                        tc = unpack2x16float(bitcast<u32>(_e3453.params.w));
                                                                        let _e3459 = tc;
                                                                        if (abs(_e3459.x) < 0.0001f) {
                                                                            let _e3465 = draw;
                                                                            tc.x = _e3465.tint.z;
                                                                        }
                                                                        let _e3468 = tc;
                                                                        if (abs(_e3468.y) < 0.0001f) {
                                                                            let _e3474 = draw;
                                                                            tc.y = _e3474.tint.w;
                                                                        }
                                                                        let _e3477 = v_uv0_1;
                                                                        let _e3478 = tc;
                                                                        uv_c = (_e3477 * _e3478);
                                                                        let _e3482 = hex_global;
                                                                        if _e3482 {
                                                                            {
                                                                                let _e3483 = uv0_dx_quad;
                                                                                let _e3484 = tc;
                                                                                uv_c_dx = (_e3483 * _e3484);
                                                                                let _e3487 = uv0_dy_quad;
                                                                                let _e3488 = tc;
                                                                                uv_c_dy = (_e3487 * _e3488);
                                                                                let _e3491 = use_hex;
                                                                                if _e3491 {
                                                                                    {
                                                                                        loop {
                                                                                            {
                                                                                                loop {
                                                                                                    {
                                                                                                        let _e3495 = uv_c;
                                                                                                        let _e3498 = hex_tile_setup(_e3495, (&_bw_2));
                                                                                                        _hs = _e3498;
                                                                                                        let _e3499 = _hs;
                                                                                                        let _e3501 = _hs;
                                                                                                        let _e3503 = uv_c_dx;
                                                                                                        let _e3504 = hex_rot_v(_e3501.cs1_, _e3503);
                                                                                                        let _e3505 = _hs;
                                                                                                        let _e3507 = uv_c_dy;
                                                                                                        let _e3508 = hex_rot_v(_e3505.cs1_, _e3507);
                                                                                                        let _e3509 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3499.uv1_, _e3504, _e3508);
                                                                                                        _c1_2 = _e3509;
                                                                                                        let _e3511 = _hs;
                                                                                                        let _e3513 = _hs;
                                                                                                        let _e3515 = uv_c_dx;
                                                                                                        let _e3516 = hex_rot_v(_e3513.cs2_, _e3515);
                                                                                                        let _e3517 = _hs;
                                                                                                        let _e3519 = uv_c_dy;
                                                                                                        let _e3520 = hex_rot_v(_e3517.cs2_, _e3519);
                                                                                                        let _e3521 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3511.uv2_, _e3516, _e3520);
                                                                                                        _c2_2 = _e3521;
                                                                                                        let _e3523 = _hs;
                                                                                                        let _e3525 = _hs;
                                                                                                        let _e3527 = uv_c_dx;
                                                                                                        let _e3528 = hex_rot_v(_e3525.cs3_, _e3527);
                                                                                                        let _e3529 = _hs;
                                                                                                        let _e3531 = uv_c_dy;
                                                                                                        let _e3532 = hex_rot_v(_e3529.cs3_, _e3531);
                                                                                                        let _e3533 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3523.uv3_, _e3528, _e3532);
                                                                                                        _c3_2 = _e3533;
                                                                                                        let _e3535 = _c1_2;
                                                                                                        let _e3536 = _c2_2;
                                                                                                        let _e3537 = _c3_2;
                                                                                                        let _e3538 = _bw_2;
                                                                                                        let _e3539 = hex_tile_weights(_e3535, _e3536, _e3537, _e3538);
                                                                                                        _hw = _e3539;
                                                                                                        let _e3540 = _c1_2;
                                                                                                        let _e3541 = _hw;
                                                                                                        let _e3544 = _c2_2;
                                                                                                        let _e3545 = _hw;
                                                                                                        let _e3549 = _c3_2;
                                                                                                        let _e3550 = _hw;
                                                                                                        c_14 = (((_e3540 * _e3541.x) + (_e3544 * _e3545.y)) + (_e3549 * _e3550.z));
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
                                                                                        let _e3558 = hex_blend;
                                                                                        if (_e3558 < 0.999f) {
                                                                                            {
                                                                                                let _e3561 = uv_c;
                                                                                                let _e3562 = uv_c_dx;
                                                                                                let _e3563 = uv_c_dy;
                                                                                                let _e3564 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3561, _e3562, _e3563);
                                                                                                let _e3565 = c_14;
                                                                                                let _e3566 = hex_blend;
                                                                                                c_14 = mix(_e3564, _e3565, vec4(_e3566));
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                } else {
                                                                                    {
                                                                                        let _e3569 = uv_c;
                                                                                        let _e3570 = uv_c_dx;
                                                                                        let _e3571 = uv_c_dy;
                                                                                        let _e3572 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3569, _e3570, _e3571);
                                                                                        c_14 = _e3572;
                                                                                    }
                                                                                }
                                                                            }
                                                                        } else {
                                                                            {
                                                                                let _e3573 = uv_c;
                                                                                let _e3574 = textureSample(layer_c_tex, layer_c_smp, _e3573);
                                                                                c_14 = _e3574;
                                                                            }
                                                                        }
                                                                        let _e3575 = sp;
                                                                        let _e3577 = c_14;
                                                                        wc = clamp((_e3575.y * _e3577.w), 0f, 1f);
                                                                        let _e3584 = wc;
                                                                        layer_c_w = _e3584;
                                                                        let _e3585 = t_1;
                                                                        let _e3586 = c_14;
                                                                        let _e3587 = wc;
                                                                        t_1 = mix(_e3585, _e3586, vec4(_e3587));
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e3594 = eye_dist;
                                                                let _e3599 = flags;
                                                                let _e3604 = flags;
                                                                if (((!(kEnvProbe) && (!(kMobileFast) || (_e3594 < 50f))) && ((_e3599 & kFlagRoad) != 0u)) && ((_e3604 & kFlagRoadNoise) != 0u)) {
                                                                    {
                                                                        let _e3609 = v_uv0_1;
                                                                        let _e3612 = textureSample(splat_map_tex, splat_map_smp, (_e3609 * 0.5f));
                                                                        road_noise_luma = dot(_e3612.xyz, vec3<f32>(0.299f, 0.587f, 0.114f));
                                                                        let _e3619 = road_noise_luma;
                                                                        noise_edge = ((_e3619 - 0.5f) * 0.3f);
                                                                    }
                                                                }
                                                                let _e3624 = v_colour_1;
                                                                raw_b = clamp(_e3624.x, 0f, 1f);
                                                                let _e3632 = raw_b;
                                                                let _e3637 = raw_b;
                                                                edge_mask_b = (smoothstep(0f, 0.12f, _e3632) * (1f - smoothstep(0.88f, 1f, _e3637)));
                                                                let _e3642 = raw_b;
                                                                let _e3643 = noise_edge;
                                                                let _e3644 = edge_mask_b;
                                                                layer_b_w = clamp((_e3642 + (_e3643 * _e3644)), 0f, 1f);
                                                                let _e3650 = t_1;
                                                                let _e3651 = b_2;
                                                                let _e3652 = layer_b_w;
                                                                t_1 = mix(_e3650, _e3651, vec4(_e3652));
                                                                let _e3655 = flags;
                                                                if ((_e3655 & kFlagLayerC) != 0u) {
                                                                    {
                                                                        let _e3659 = draw;
                                                                        tc_1 = unpack2x16float(bitcast<u32>(_e3659.params.w));
                                                                        let _e3665 = tc_1;
                                                                        if (abs(_e3665.x) < 0.0001f) {
                                                                            let _e3671 = draw;
                                                                            tc_1.x = _e3671.tint.z;
                                                                        }
                                                                        let _e3674 = tc_1;
                                                                        if (abs(_e3674.y) < 0.0001f) {
                                                                            let _e3680 = draw;
                                                                            tc_1.y = _e3680.tint.w;
                                                                        }
                                                                        let _e3683 = v_uv0_1;
                                                                        let _e3684 = tc_1;
                                                                        uv_c_1 = (_e3683 * _e3684);
                                                                        let _e3688 = hex_global;
                                                                        if _e3688 {
                                                                            {
                                                                                let _e3689 = uv0_dx_quad;
                                                                                let _e3690 = tc_1;
                                                                                uv_c_dx_1 = (_e3689 * _e3690);
                                                                                let _e3693 = uv0_dy_quad;
                                                                                let _e3694 = tc_1;
                                                                                uv_c_dy_1 = (_e3693 * _e3694);
                                                                                let _e3697 = use_hex;
                                                                                if _e3697 {
                                                                                    {
                                                                                        loop {
                                                                                            {
                                                                                                loop {
                                                                                                    {
                                                                                                        let _e3701 = uv_c_1;
                                                                                                        let _e3704 = hex_tile_setup(_e3701, (&_bw_3));
                                                                                                        _hs_1 = _e3704;
                                                                                                        let _e3705 = _hs_1;
                                                                                                        let _e3707 = _hs_1;
                                                                                                        let _e3709 = uv_c_dx_1;
                                                                                                        let _e3710 = hex_rot_v(_e3707.cs1_, _e3709);
                                                                                                        let _e3711 = _hs_1;
                                                                                                        let _e3713 = uv_c_dy_1;
                                                                                                        let _e3714 = hex_rot_v(_e3711.cs1_, _e3713);
                                                                                                        let _e3715 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3705.uv1_, _e3710, _e3714);
                                                                                                        _c1_3 = _e3715;
                                                                                                        let _e3717 = _hs_1;
                                                                                                        let _e3719 = _hs_1;
                                                                                                        let _e3721 = uv_c_dx_1;
                                                                                                        let _e3722 = hex_rot_v(_e3719.cs2_, _e3721);
                                                                                                        let _e3723 = _hs_1;
                                                                                                        let _e3725 = uv_c_dy_1;
                                                                                                        let _e3726 = hex_rot_v(_e3723.cs2_, _e3725);
                                                                                                        let _e3727 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3717.uv2_, _e3722, _e3726);
                                                                                                        _c2_3 = _e3727;
                                                                                                        let _e3729 = _hs_1;
                                                                                                        let _e3731 = _hs_1;
                                                                                                        let _e3733 = uv_c_dx_1;
                                                                                                        let _e3734 = hex_rot_v(_e3731.cs3_, _e3733);
                                                                                                        let _e3735 = _hs_1;
                                                                                                        let _e3737 = uv_c_dy_1;
                                                                                                        let _e3738 = hex_rot_v(_e3735.cs3_, _e3737);
                                                                                                        let _e3739 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3729.uv3_, _e3734, _e3738);
                                                                                                        _c3_3 = _e3739;
                                                                                                        let _e3741 = _c1_3;
                                                                                                        let _e3742 = _c2_3;
                                                                                                        let _e3743 = _c3_3;
                                                                                                        let _e3744 = _bw_3;
                                                                                                        let _e3745 = hex_tile_weights(_e3741, _e3742, _e3743, _e3744);
                                                                                                        _hw_1 = _e3745;
                                                                                                        let _e3746 = _c1_3;
                                                                                                        let _e3747 = _hw_1;
                                                                                                        let _e3750 = _c2_3;
                                                                                                        let _e3751 = _hw_1;
                                                                                                        let _e3755 = _c3_3;
                                                                                                        let _e3756 = _hw_1;
                                                                                                        c_15 = (((_e3746 * _e3747.x) + (_e3750 * _e3751.y)) + (_e3755 * _e3756.z));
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
                                                                                        let _e3764 = hex_blend;
                                                                                        if (_e3764 < 0.999f) {
                                                                                            {
                                                                                                let _e3767 = uv_c_1;
                                                                                                let _e3768 = uv_c_dx_1;
                                                                                                let _e3769 = uv_c_dy_1;
                                                                                                let _e3770 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3767, _e3768, _e3769);
                                                                                                let _e3771 = c_15;
                                                                                                let _e3772 = hex_blend;
                                                                                                c_15 = mix(_e3770, _e3771, vec4(_e3772));
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                } else {
                                                                                    {
                                                                                        let _e3775 = uv_c_1;
                                                                                        let _e3776 = uv_c_dx_1;
                                                                                        let _e3777 = uv_c_dy_1;
                                                                                        let _e3778 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3775, _e3776, _e3777);
                                                                                        c_15 = _e3778;
                                                                                    }
                                                                                }
                                                                            }
                                                                        } else {
                                                                            {
                                                                                let _e3779 = uv_c_1;
                                                                                let _e3780 = textureSample(layer_c_tex, layer_c_smp, _e3779);
                                                                                c_15 = _e3780;
                                                                            }
                                                                        }
                                                                        let _e3781 = v_colour_1;
                                                                        raw_c = clamp(_e3781.y, 0f, 1f);
                                                                        let _e3789 = raw_c;
                                                                        let _e3794 = raw_c;
                                                                        edge_mask_c = (smoothstep(0f, 0.12f, _e3789) * (1f - smoothstep(0.88f, 1f, _e3794)));
                                                                        let _e3799 = raw_c;
                                                                        let _e3800 = noise_edge;
                                                                        let _e3801 = edge_mask_c;
                                                                        layer_c_w = clamp((_e3799 + (_e3800 * _e3801)), 0f, 1f);
                                                                        let _e3807 = t_1;
                                                                        let _e3808 = c_15;
                                                                        let _e3809 = layer_c_w;
                                                                        t_1 = mix(_e3807, _e3808, vec4(_e3809));
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e3816 = flags;
                                                if (((kWorldPassMode != 2i) && !(kEnvProbe)) && ((_e3816 & kFlagRoad) != 0u)) {
                                                    {
                                                        let _e3821 = flags;
                                                        let _e3826 = eye_dist;
                                                        if (((_e3821 & kFlagRoadNoise) != 0u) && (!(kMobileFast) || (_e3826 < 50f))) {
                                                            {
                                                                let _e3831 = road_noise_luma;
                                                                if (_e3831 >= 0f) {
                                                                    let _e3834 = road_noise_luma;
                                                                    local_60 = _e3834;
                                                                } else {
                                                                    let _e3835 = v_uv0_1;
                                                                    let _e3838 = textureSample(splat_map_tex, splat_map_smp, (_e3835 * 0.5f));
                                                                    local_60 = dot(_e3838.xyz, vec3<f32>(0.299f, 0.587f, 0.114f));
                                                                }
                                                                let _e3846 = local_60;
                                                                rn_spec = _e3846;
                                                                let _e3848 = road_spec_mod;
                                                                let _e3851 = rn_spec;
                                                                road_spec_mod = (_e3848 * mix(0.88f, 1.12f, _e3851));
                                                            }
                                                        }
                                                        let _e3854 = flags;
                                                        let _e3859 = eye_dist;
                                                        if (((_e3854 & kFlagRoadModulate) != 0u) && (!(kMobileFast) || (_e3859 < 85f))) {
                                                            {
                                                                let _e3864 = v_uv1_1;
                                                                let _e3865 = textureSample(spec_map_tex, spec_map_smp, _e3864);
                                                                r_mod = _e3865.xyz;
                                                                let _e3868 = t_1;
                                                                let _e3870 = t_1;
                                                                let _e3876 = r_mod;
                                                                let _e3883 = (_e3870.xyz * clamp(mix(vec3(0.82f), vec3(1.16f), _e3876), vec3(0.75f), vec3(1.22f)));
                                                                t_1.x = _e3883.x;
                                                                t_1.y = _e3883.y;
                                                                t_1.z = _e3883.z;
                                                                let _e3890 = road_spec_mod;
                                                                let _e3893 = r_mod;
                                                                road_spec_mod = (_e3890 * mix(0.86f, 1.14f, dot(_e3893, vec3(0.3333f))));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e3899 = flags;
                                                if ((_e3899 & kFlagVertexLit) != 0u) {
                                                    {
                                                        let _e3903 = v_colour_1;
                                                        vc = max(_e3903.xyz, vec3(0f));
                                                        let _e3909 = t_1;
                                                        let _e3911 = t_1;
                                                        if kMobileFast {
                                                            let _e3913 = vc;
                                                            let _e3914 = vc;
                                                            local_61 = (_e3913 * _e3914);
                                                        } else {
                                                            let _e3916 = vc;
                                                            local_61 = pow(_e3916, vec3(2.2f));
                                                        }
                                                        let _e3921 = local_61;
                                                        let _e3922 = (_e3911.xyz * _e3921);
                                                        t_1.x = _e3922.x;
                                                        t_1.y = _e3922.y;
                                                        t_1.z = _e3922.z;
                                                    }
                                                }
                                            }
                                        } else {
                                            let _e3929 = flags;
                                            if ((_e3929 & kFlagVertexLit) != 0u) {
                                                {
                                                    let _e3933 = v_colour_1;
                                                    vc_1 = max(_e3933.xyz, vec3(0f));
                                                    if kMobileFast {
                                                        let _e3939 = vc_1;
                                                        let _e3940 = vc_1;
                                                        local_62 = (_e3939 * _e3940);
                                                    } else {
                                                        let _e3942 = vc_1;
                                                        local_62 = pow(_e3942, vec3(2.2f));
                                                    }
                                                    let _e3947 = local_62;
                                                    let _e3948 = draw;
                                                    let _e3951 = (_e3947 * _e3948.tint.xyz);
                                                    let _e3952 = v_colour_1;
                                                    t_1 = vec4<f32>(_e3951.x, _e3951.y, _e3951.z, _e3952.w);
                                                }
                                            } else {
                                                {
                                                    let _e3958 = draw;
                                                    let _e3960 = _e3958.tint.xyz;
                                                    t_1 = vec4<f32>(_e3960.x, _e3960.y, _e3960.z, 1f);
                                                }
                                            }
                                        }
                                        let _e3971 = blend_2;
                                        if (((kWorldPassMode == 3i) || (kWorldPassMode == 5i)) && (_e3971 == kAdditive)) {
                                            {
                                                let _e3974 = t_1;
                                                add_col = _e3974;
                                                let _e3976 = flags;
                                                let _e3980 = flags;
                                                let _e3985 = flags;
                                                if ((((_e3976 & kFlagTextured) != 0u) && ((_e3980 & kFlagVertexBlend) != 0u)) && ((_e3985 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e3990 = frame;
                                                        t_sec_1 = _e3990.env_basis_x.w;
                                                        let _e3994 = v_uv0_1;
                                                        let _e3995 = draw;
                                                        base_uv = (_e3994 * _e3995.tint.xy);
                                                        let _e4000 = base_uv;
                                                        let _e4002 = t_sec_1;
                                                        let _e4008 = textureSample(albedo_tex, albedo_smp, (_e4000 + vec2<f32>(0f, (-(_e4002) * 0.78f))));
                                                        f1_ = _e4008;
                                                        let _e4010 = base_uv;
                                                        let _e4016 = t_sec_1;
                                                        let _e4022 = textureSample(albedo_tex, albedo_smp, ((_e4010 * vec2<f32>(1.12f, 0.92f)) + vec2<f32>(0.17f, (-(_e4016) * 1.24f))));
                                                        f2_ = _e4022;
                                                        let _e4024 = f1_;
                                                        let _e4026 = f2_;
                                                        let _e4030 = mix(_e4024.xyz, _e4026.xyz, vec3(0.42f));
                                                        let _e4031 = f1_;
                                                        let _e4033 = f2_;
                                                        add_col = vec4<f32>(_e4030.x, _e4030.y, _e4030.z, clamp(max(_e4031.w, (_e4033.w * 0.85f)), 0f, 1f));
                                                        let _e4045 = v_uv0_1;
                                                        let _e4046 = draw;
                                                        let _e4051 = t_sec_1;
                                                        let _e4057 = textureSample(layer_b_tex, layer_b_smp, ((_e4045 * _e4046.tint.zw) + vec2<f32>(0f, (-(_e4051) * 0.45f))));
                                                        op = _e4057;
                                                        let _e4060 = add_col;
                                                        let _e4062 = op;
                                                        if (_e4062.w < 0.99f) {
                                                            let _e4066 = op;
                                                            local_63 = _e4066.w;
                                                        } else {
                                                            let _e4068 = op;
                                                            local_63 = dot(_e4068.xyz, vec3(0.3333f));
                                                        }
                                                        let _e4074 = local_63;
                                                        add_col.w = (_e4060.w * clamp(_e4074, 0f, 1f));
                                                        let _e4082 = up_10;
                                                        let _e4083 = sun_8;
                                                        sun_above_a = smoothstep(-0.04f, 0.16f, dot(_e4082, _e4083));
                                                        let _e4087 = sky_col;
                                                        let _e4090 = sun_col;
                                                        let _e4092 = sun_above_a;
                                                        foam_lit = ((_e4087 * 0.78f) + (_e4090 * (0.48f * _e4092)));
                                                        let _e4097 = add_col;
                                                        let _e4099 = add_col;
                                                        let _e4101 = foam_lit;
                                                        let _e4107 = (_e4099.xyz * clamp(_e4101, vec3(0.04f), vec3(1.15f)));
                                                        add_col.x = _e4107.x;
                                                        add_col.y = _e4107.y;
                                                        add_col.z = _e4107.z;
                                                        let _e4115 = add_col;
                                                        let _e4117 = frame;
                                                        add_col.w = clamp((_e4115.w * clamp(_e4117.mat_foliage_water.w, 0f, 2.5f)), 0f, 1f);
                                                    }
                                                }
                                                let _e4127 = add_col;
                                                let _e4129 = add_col;
                                                let _e4132 = v_colour_1;
                                                let _e4135 = draw;
                                                let _e4139 = v_position_1;
                                                let _e4140 = up_10;
                                                let _e4141 = haze_transmittance(_e4139, _e4140);
                                                add_lin = ((((_e4127.xyz * _e4129.w) * _e4132.w) * _e4135.up.w) * _e4141);
                                                let _e4144 = add_lin;
                                                let _e4145 = out_rgb(_e4144);
                                                out_color = vec4<f32>(_e4145.x, _e4145.y, _e4145.z, 0f);
                                                return;
                                            }
                                        } else {
                                            {
                                                let _e4156 = blend_2;
                                                if (((kWorldPassMode == 2i) || (kWorldPassMode == 3i)) && (_e4156 == kCoverage)) {
                                                    {
                                                        let _e4161 = have_early_cutout;
                                                        if ((kWorldPassMode == 2i) && _e4161) {
                                                            {
                                                                let _e4163 = early_a2c_alpha;
                                                                a2c_alpha = _e4163;
                                                            }
                                                        } else {
                                                            {
                                                                let _e4164 = t_1;
                                                                let _e4166 = fwidth(_e4164.w);
                                                                a_fw = clamp(max(_e4166, 0.0001f), 0.015f, 0.16f);
                                                                let _e4173 = t_1;
                                                                if (_e4173.w >= 0.85f) {
                                                                    local_64 = 1f;
                                                                } else {
                                                                    let _e4178 = t_1;
                                                                    let _e4182 = a_fw;
                                                                    local_64 = clamp((((_e4178.w - 0.42f) / _e4182) + 0.5f), 0f, 1f);
                                                                }
                                                                let _e4190 = local_64;
                                                                a2c_alpha = _e4190;
                                                                let _e4191 = flags;
                                                                let _e4195 = t_1;
                                                                let _e4200 = a2c_alpha;
                                                                if ((((_e4191 & kFlagAlphaTest) != 0u) && (_e4195.w < 0.42f)) || (_e4200 <= 0.004f)) {
                                                                    discard;
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e4204 = flags;
                                                if ((_e4204 & kFlagBillboard) != 0u) {
                                                    let _e4208 = t_1;
                                                    let _e4210 = t_1;
                                                    let _e4213 = v_colour_1;
                                                    let _e4222 = (_e4210.xyz * (1.85f * pow(max(_e4213.xyz, vec3(0f)), vec3(1.35f))));
                                                    t_1.x = _e4222.x;
                                                    t_1.y = _e4222.y;
                                                    t_1.z = _e4222.z;
                                                }
                                                let _e4229 = n_geom;
                                                n_16 = _e4229;
                                                let _e4236 = flags;
                                                let _e4241 = flags;
                                                let _e4246 = flags;
                                                let _e4254 = flags;
                                                if (((((!(kEnvProbe) && !(kMobileFast)) && ((_e4236 & kFlagNormalMap) != 0u)) && ((_e4241 & kFlagBillboard) == 0u)) && ((_e4246 & 12u) != 0u)) && ((_e4254 & kFlagRoadModulate) == 0u)) {
                                                    {
                                                        let _e4259 = flags;
                                                        let _e4266 = flags;
                                                        explicit_norm_b = (((_e4259 & 1081344u) == 0u) && ((_e4266 & kFlagWaterNormalB) != 0u));
                                                        let _e4272 = explicit_norm_b;
                                                        if _e4272 {
                                                            {
                                                                spec_slot_is_norm_b = true;
                                                            }
                                                        } else {
                                                            let _e4274 = flags;
                                                            if ((_e4274 & kFlagSpecMap) != 0u) {
                                                                {
                                                                    let _e4281 = textureSampleLevel(spec_map_tex, spec_map_smp, vec2(0.5f), 10f);
                                                                    sp_avg = _e4281;
                                                                    let _e4283 = sp_avg;
                                                                    let _e4287 = sp_avg;
                                                                    let _e4292 = sp_avg;
                                                                    let _e4300 = sp_avg;
                                                                    if ((((_e4283.z < 0.001f) && (_e4287.w > 0.995f)) && (abs((_e4292.x - 0.5f)) < 0.2f)) && (abs((_e4300.y - 0.5f)) < 0.2f)) {
                                                                        {
                                                                            spec_slot_is_norm_b = true;
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e4310 = flags;
                                                let _e4315 = flags;
                                                let _e4320 = draw;
                                                if (((!(kEnvProbe) && ((_e4310 & kFlagNormalMap) != 0u)) && ((_e4315 & kFlagBillboard) == 0u)) && (_e4320.params.z < 0.5f)) {
                                                    {
                                                        if kMobileFast {
                                                            let _e4326 = flags;
                                                            if ((_e4326 & kFlagRoad) != 0u) {
                                                                local_65 = 24f;
                                                            } else {
                                                                local_65 = 22f;
                                                            }
                                                            let _e4333 = local_65;
                                                            local_67 = _e4333;
                                                        } else {
                                                            let _e4334 = flags;
                                                            if ((_e4334 & kFlagRoad) != 0u) {
                                                                local_66 = 95f;
                                                            } else {
                                                                local_66 = 75f;
                                                            }
                                                            let _e4341 = local_66;
                                                            local_67 = _e4341;
                                                        }
                                                        let _e4343 = local_67;
                                                        nm_near = _e4343;
                                                        if kMobileFast {
                                                            let _e4345 = flags;
                                                            if ((_e4345 & kFlagRoad) != 0u) {
                                                                local_68 = 44f;
                                                            } else {
                                                                local_68 = 40f;
                                                            }
                                                            let _e4352 = local_68;
                                                            local_70 = _e4352;
                                                        } else {
                                                            let _e4353 = flags;
                                                            if ((_e4353 & kFlagRoad) != 0u) {
                                                                local_69 = 165f;
                                                            } else {
                                                                local_69 = 130f;
                                                            }
                                                            let _e4360 = local_69;
                                                            local_70 = _e4360;
                                                        }
                                                        let _e4362 = local_70;
                                                        nm_far = _e4362;
                                                        let _e4365 = nm_near;
                                                        let _e4366 = nm_far;
                                                        let _e4367 = eye_dist;
                                                        fade_nm = (1f - smoothstep(_e4365, _e4366, _e4367));
                                                        let _e4371 = fade_nm;
                                                        if (_e4371 > 0.001f) {
                                                            {
                                                                let _e4379 = frame;
                                                                hex_global_nm = (((kEnableHexTiling && (kWorldPassMode != 2i)) && !(kMobileFast)) && (_e4379.shadow_bias.z > 0.5f));
                                                                let _e4386 = v_uv0_1;
                                                                let _e4387 = draw;
                                                                nm_uv = (_e4386 * _e4387.tint.xy);
                                                                let _e4392 = dp1_quad;
                                                                nm_dp1_ = _e4392;
                                                                let _e4394 = dp2_quad;
                                                                nm_dp2_ = _e4394;
                                                                let _e4396 = uv0_dx_quad;
                                                                let _e4397 = draw;
                                                                nm_dx = (_e4396 * _e4397.tint.xy);
                                                                let _e4402 = uv0_dy_quad;
                                                                let _e4403 = draw;
                                                                nm_dy = (_e4402 * _e4403.tint.xy);
                                                                let _e4409 = hex_global_nm;
                                                                if _e4409 {
                                                                    {
                                                                        let _e4410 = use_hex;
                                                                        if _e4410 {
                                                                            {
                                                                                loop {
                                                                                    {
                                                                                        let _e4411 = hex_a;
                                                                                        let _e4413 = hex_a;
                                                                                        let _e4415 = hex_a;
                                                                                        let _e4417 = nm_dx;
                                                                                        let _e4418 = hex_rot_v(_e4415.cs1_, _e4417);
                                                                                        let _e4419 = hex_a;
                                                                                        let _e4421 = nm_dy;
                                                                                        let _e4422 = hex_rot_v(_e4419.cs1_, _e4421);
                                                                                        let _e4423 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4413.uv1_, _e4418, _e4422);
                                                                                        let _e4430 = hex_rot_t(_e4411.cs1_, ((_e4423.xy * 2f) - vec2(1f)));
                                                                                        _n1_ = _e4430;
                                                                                        let _e4432 = hex_a;
                                                                                        let _e4434 = hex_a;
                                                                                        let _e4436 = hex_a;
                                                                                        let _e4438 = nm_dx;
                                                                                        let _e4439 = hex_rot_v(_e4436.cs2_, _e4438);
                                                                                        let _e4440 = hex_a;
                                                                                        let _e4442 = nm_dy;
                                                                                        let _e4443 = hex_rot_v(_e4440.cs2_, _e4442);
                                                                                        let _e4444 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4434.uv2_, _e4439, _e4443);
                                                                                        let _e4451 = hex_rot_t(_e4432.cs2_, ((_e4444.xy * 2f) - vec2(1f)));
                                                                                        _n2_ = _e4451;
                                                                                        let _e4453 = hex_a;
                                                                                        let _e4455 = hex_a;
                                                                                        let _e4457 = hex_a;
                                                                                        let _e4459 = nm_dx;
                                                                                        let _e4460 = hex_rot_v(_e4457.cs3_, _e4459);
                                                                                        let _e4461 = hex_a;
                                                                                        let _e4463 = nm_dy;
                                                                                        let _e4464 = hex_rot_v(_e4461.cs3_, _e4463);
                                                                                        let _e4465 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4455.uv3_, _e4460, _e4464);
                                                                                        let _e4472 = hex_rot_t(_e4453.cs3_, ((_e4465.xy * 2f) - vec2(1f)));
                                                                                        _n3_ = _e4472;
                                                                                        let _e4474 = _n1_;
                                                                                        let _e4475 = hex_w_a;
                                                                                        let _e4478 = _n2_;
                                                                                        let _e4479 = hex_w_a;
                                                                                        let _e4483 = _n3_;
                                                                                        let _e4484 = hex_w_a;
                                                                                        nm_dxy = (((_e4474 * _e4475.x) + (_e4478 * _e4479.y)) + (_e4483 * _e4484.z));
                                                                                    }
                                                                                    if true {
                                                                                        break;
                                                                                    }
                                                                                }
                                                                                let _e4490 = hex_blend;
                                                                                if (_e4490 < 0.999f) {
                                                                                    {
                                                                                        let _e4493 = nm_uv;
                                                                                        let _e4494 = nm_dx;
                                                                                        let _e4495 = nm_dy;
                                                                                        let _e4496 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4493, _e4494, _e4495);
                                                                                        let _e4503 = nm_dxy;
                                                                                        let _e4504 = hex_blend;
                                                                                        nm_dxy = mix(((_e4496.xy * 2f) - vec2(1f)), _e4503, vec2(_e4504));
                                                                                    }
                                                                                }
                                                                            }
                                                                        } else {
                                                                            {
                                                                                let _e4507 = nm_uv;
                                                                                let _e4508 = nm_dx;
                                                                                let _e4509 = nm_dy;
                                                                                let _e4510 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4507, _e4508, _e4509);
                                                                                nm_dxy = ((_e4510.xy * 2f) - vec2(1f));
                                                                            }
                                                                        }
                                                                    }
                                                                } else {
                                                                    {
                                                                        let _e4517 = nm_uv;
                                                                        let _e4518 = nm_dx;
                                                                        let _e4519 = nm_dy;
                                                                        let _e4520 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4517, _e4518, _e4519);
                                                                        nm_dxy = ((_e4520.xy * 2f) - vec2(1f));
                                                                    }
                                                                }
                                                                let _e4527 = n_geom;
                                                                let _e4528 = nm_dp1_;
                                                                let _e4529 = nm_dp2_;
                                                                let _e4530 = nm_dx;
                                                                let _e4531 = nm_dy;
                                                                let _e4532 = nm_dxy;
                                                                let _e4533 = perturb_normal_dxy_dp_duv(_e4527, _e4528, _e4529, _e4530, _e4531, _e4532);
                                                                np = _e4533;
                                                                let _e4537 = spec_slot_is_norm_b;
                                                                let _e4538 = layer_b_w;
                                                                if (_e4537 && (_e4538 > 0.01f)) {
                                                                    {
                                                                        let _e4542 = uv0_dx_quad;
                                                                        let _e4543 = draw;
                                                                        sb_dx = (_e4542 * _e4543.tint.zw);
                                                                        let _e4548 = uv0_dy_quad;
                                                                        let _e4549 = draw;
                                                                        sb_dy = (_e4548 * _e4549.tint.zw);
                                                                        let _e4555 = hex_global_nm;
                                                                        let _e4556 = use_hex;
                                                                        if (_e4555 && _e4556) {
                                                                            {
                                                                                loop {
                                                                                    {
                                                                                        let _e4558 = hex_b;
                                                                                        let _e4560 = hex_b;
                                                                                        let _e4562 = hex_b;
                                                                                        let _e4564 = sb_dx;
                                                                                        let _e4565 = hex_rot_v(_e4562.cs1_, _e4564);
                                                                                        let _e4566 = hex_b;
                                                                                        let _e4568 = sb_dy;
                                                                                        let _e4569 = hex_rot_v(_e4566.cs1_, _e4568);
                                                                                        let _e4570 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4560.uv1_, _e4565, _e4569);
                                                                                        let _e4577 = hex_rot_t(_e4558.cs1_, ((_e4570.xy * 2f) - vec2(1f)));
                                                                                        _n1_1 = _e4577;
                                                                                        let _e4579 = hex_b;
                                                                                        let _e4581 = hex_b;
                                                                                        let _e4583 = hex_b;
                                                                                        let _e4585 = sb_dx;
                                                                                        let _e4586 = hex_rot_v(_e4583.cs2_, _e4585);
                                                                                        let _e4587 = hex_b;
                                                                                        let _e4589 = sb_dy;
                                                                                        let _e4590 = hex_rot_v(_e4587.cs2_, _e4589);
                                                                                        let _e4591 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4581.uv2_, _e4586, _e4590);
                                                                                        let _e4598 = hex_rot_t(_e4579.cs2_, ((_e4591.xy * 2f) - vec2(1f)));
                                                                                        _n2_1 = _e4598;
                                                                                        let _e4600 = hex_b;
                                                                                        let _e4602 = hex_b;
                                                                                        let _e4604 = hex_b;
                                                                                        let _e4606 = sb_dx;
                                                                                        let _e4607 = hex_rot_v(_e4604.cs3_, _e4606);
                                                                                        let _e4608 = hex_b;
                                                                                        let _e4610 = sb_dy;
                                                                                        let _e4611 = hex_rot_v(_e4608.cs3_, _e4610);
                                                                                        let _e4612 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4602.uv3_, _e4607, _e4611);
                                                                                        let _e4619 = hex_rot_t(_e4600.cs3_, ((_e4612.xy * 2f) - vec2(1f)));
                                                                                        _n3_1 = _e4619;
                                                                                        let _e4621 = _n1_1;
                                                                                        let _e4622 = hex_w_b;
                                                                                        let _e4625 = _n2_1;
                                                                                        let _e4626 = hex_w_b;
                                                                                        let _e4630 = _n3_1;
                                                                                        let _e4631 = hex_w_b;
                                                                                        nm_b_dxy = (((_e4621 * _e4622.x) + (_e4625 * _e4626.y)) + (_e4630 * _e4631.z));
                                                                                    }
                                                                                    if true {
                                                                                        break;
                                                                                    }
                                                                                }
                                                                                let _e4637 = hex_blend;
                                                                                if (_e4637 < 0.999f) {
                                                                                    {
                                                                                        let _e4640 = uv_b_saved;
                                                                                        let _e4641 = sb_dx;
                                                                                        let _e4642 = sb_dy;
                                                                                        let _e4643 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4640, _e4641, _e4642);
                                                                                        let _e4650 = nm_b_dxy;
                                                                                        let _e4651 = hex_blend;
                                                                                        nm_b_dxy = mix(((_e4643.xy * 2f) - vec2(1f)), _e4650, vec2(_e4651));
                                                                                    }
                                                                                }
                                                                            }
                                                                        } else {
                                                                            {
                                                                                let _e4654 = uv_b_saved;
                                                                                let _e4655 = sb_dx;
                                                                                let _e4656 = sb_dy;
                                                                                let _e4657 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4654, _e4655, _e4656);
                                                                                nm_b_dxy = ((_e4657.xy * 2f) - vec2(1f));
                                                                            }
                                                                        }
                                                                        let _e4664 = n_geom;
                                                                        let _e4665 = dp1_quad;
                                                                        let _e4666 = dp2_quad;
                                                                        let _e4667 = sb_dx;
                                                                        let _e4668 = sb_dy;
                                                                        let _e4669 = nm_b_dxy;
                                                                        let _e4670 = perturb_normal_dxy_dp_duv(_e4664, _e4665, _e4666, _e4667, _e4668, _e4669);
                                                                        np_b = _e4670;
                                                                        let _e4672 = np;
                                                                        np_h0_ = _e4672;
                                                                        let _e4674 = np_b;
                                                                        np_h1_ = _e4674;
                                                                        let _e4676 = np_h0_;
                                                                        let _e4677 = np_h1_;
                                                                        let _e4678 = layer_b_w;
                                                                        np_m = mix(_e4676, _e4677, vec3(_e4678));
                                                                        let _e4682 = np_m;
                                                                        let _e4683 = np_m;
                                                                        np_l2_ = dot(_e4682, _e4683);
                                                                        let _e4686 = np_l2_;
                                                                        if (_e4686 > 0.000001f) {
                                                                            let _e4689 = np_m;
                                                                            let _e4690 = np_l2_;
                                                                            local_71 = vec3<f32>((_e4689 * inverseSqrt(_e4690)));
                                                                        } else {
                                                                            let _e4694 = n_geom;
                                                                            local_71 = _e4694;
                                                                        }
                                                                        let _e4696 = local_71;
                                                                        np = _e4696;
                                                                    }
                                                                }
                                                                let _e4697 = spec_slot_is_norm_b;
                                                                let _e4699 = flags;
                                                                let _e4704 = layer_b_w;
                                                                let _e4707 = layer_c_w;
                                                                if ((!(_e4697) && ((_e4699 & kFlagRoad) != 0u)) && ((_e4704 > 0.01f) || (_e4707 > 0.01f))) {
                                                                    {
                                                                        let _e4712 = nm_strength;
                                                                        let _e4715 = layer_b_w;
                                                                        let _e4719 = layer_c_w;
                                                                        nm_strength = (_e4712 * (mix(1f, 0.58f, _e4715) * mix(1f, 0.45f, _e4719)));
                                                                    }
                                                                }
                                                                let _e4723 = n_geom;
                                                                n_h0_ = _e4723;
                                                                let _e4725 = np;
                                                                n_h1_ = _e4725;
                                                                let _e4727 = n_h0_;
                                                                let _e4728 = n_h1_;
                                                                let _e4729 = fade_nm;
                                                                let _e4730 = nm_strength;
                                                                n_m = mix(_e4727, _e4728, vec3((_e4729 * _e4730)));
                                                                let _e4735 = n_m;
                                                                let _e4736 = n_m;
                                                                n_l2_ = dot(_e4735, _e4736);
                                                                let _e4739 = n_l2_;
                                                                if (_e4739 > 0.000001f) {
                                                                    let _e4742 = n_m;
                                                                    let _e4743 = n_l2_;
                                                                    local_72 = vec3<f32>((_e4742 * inverseSqrt(_e4743)));
                                                                } else {
                                                                    let _e4747 = n_geom;
                                                                    local_72 = _e4747;
                                                                }
                                                                let _e4749 = local_72;
                                                                n_16 = _e4749;
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e4753 = flags;
                                                let _e4758 = spec_slot_is_norm_b;
                                                let _e4761 = flags;
                                                let _e4766 = flags;
                                                let _e4774 = flags;
                                                has_real_spec = ((((!(kEnvProbe) && ((_e4753 & kFlagSpecMap) != 0u)) && !(_e4758)) && ((_e4761 & kFlagBillboard) == 0u)) && !(((kMobileFast && ((_e4766 & 12u) != 0u)) && ((_e4774 & kFlagNormalMap) != 0u))));
                                                let _e4782 = has_real_spec;
                                                if _e4782 {
                                                    {
                                                        let _e4783 = v_uv0_1;
                                                        let _e4784 = draw;
                                                        sp_uv = (_e4783 * _e4784.tint.xy);
                                                        let _e4789 = uv0_dx_quad;
                                                        let _e4790 = draw;
                                                        sp_dx = (_e4789 * _e4790.tint.xy);
                                                        let _e4795 = uv0_dy_quad;
                                                        let _e4796 = draw;
                                                        sp_dy = (_e4795 * _e4796.tint.xy);
                                                        let _e4804 = frame;
                                                        let _e4810 = use_hex;
                                                        if (((kEnableHexTiling && !(kMobileFast)) && (_e4804.shadow_bias.z > 0.5f)) && _e4810) {
                                                            {
                                                                loop {
                                                                    {
                                                                        let _e4812 = hex_a;
                                                                        let _e4814 = hex_a;
                                                                        let _e4816 = sp_dx;
                                                                        let _e4817 = hex_rot_v(_e4814.cs1_, _e4816);
                                                                        let _e4818 = hex_a;
                                                                        let _e4820 = sp_dy;
                                                                        let _e4821 = hex_rot_v(_e4818.cs1_, _e4820);
                                                                        let _e4822 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4812.uv1_, _e4817, _e4821);
                                                                        _s1_ = _e4822;
                                                                        let _e4824 = hex_a;
                                                                        let _e4826 = hex_a;
                                                                        let _e4828 = sp_dx;
                                                                        let _e4829 = hex_rot_v(_e4826.cs2_, _e4828);
                                                                        let _e4830 = hex_a;
                                                                        let _e4832 = sp_dy;
                                                                        let _e4833 = hex_rot_v(_e4830.cs2_, _e4832);
                                                                        let _e4834 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4824.uv2_, _e4829, _e4833);
                                                                        _s2_ = _e4834;
                                                                        let _e4836 = hex_a;
                                                                        let _e4838 = hex_a;
                                                                        let _e4840 = sp_dx;
                                                                        let _e4841 = hex_rot_v(_e4838.cs3_, _e4840);
                                                                        let _e4842 = hex_a;
                                                                        let _e4844 = sp_dy;
                                                                        let _e4845 = hex_rot_v(_e4842.cs3_, _e4844);
                                                                        let _e4846 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4836.uv3_, _e4841, _e4845);
                                                                        _s3_ = _e4846;
                                                                        let _e4848 = _s1_;
                                                                        let _e4849 = hex_w_a;
                                                                        let _e4852 = _s2_;
                                                                        let _e4853 = hex_w_a;
                                                                        let _e4857 = _s3_;
                                                                        let _e4858 = hex_w_a;
                                                                        sp_sample = (((_e4848 * _e4849.x) + (_e4852 * _e4853.y)) + (_e4857 * _e4858.z));
                                                                    }
                                                                    if true {
                                                                        break;
                                                                    }
                                                                }
                                                                let _e4864 = hex_blend;
                                                                if (_e4864 < 0.999f) {
                                                                    {
                                                                        let _e4867 = sp_uv;
                                                                        let _e4868 = sp_dx;
                                                                        let _e4869 = sp_dy;
                                                                        let _e4870 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4867, _e4868, _e4869);
                                                                        let _e4871 = sp_sample;
                                                                        let _e4872 = hex_blend;
                                                                        sp_sample = mix(_e4870, _e4871, vec4(_e4872));
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e4875 = sp_uv;
                                                                let _e4876 = sp_dx;
                                                                let _e4877 = sp_dy;
                                                                let _e4878 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4875, _e4876, _e4877);
                                                                sp_sample = _e4878;
                                                            }
                                                        }
                                                        let _e4879 = sp_sample;
                                                        spec_mask = dot(_e4879.xyz, vec3(0.3333f));
                                                    }
                                                }
                                                let _e4890 = flags;
                                                if ((_e4890 & 1097776u) == 0u) {
                                                    {
                                                        let _e4903 = draw;
                                                        lmp = unpack2x16float(bitcast<u32>(_e4903.params.w));
                                                        let _e4909 = lmp;
                                                        let _e4914 = lmp;
                                                        if ((_e4909.y < -0.01f) && (_e4914.y >= -4.5f)) {
                                                            {
                                                                let _e4920 = lmp;
                                                                refl_strength = -(_e4920.y);
                                                                let _e4923 = flags;
                                                                let _e4927 = lmp;
                                                                let _e4932 = lmp;
                                                                if ((((_e4923 & kFlagLightMap) != 0u) && (_e4927.x > 0.01f)) && (_e4932.x <= 6f)) {
                                                                    let _e4937 = lmp;
                                                                    lm_scale = _e4937.x;
                                                                }
                                                            }
                                                        } else {
                                                            let _e4939 = flags;
                                                            let _e4943 = lmp;
                                                            let _e4948 = lmp;
                                                            if ((((_e4939 & kFlagLightMap) != 0u) && (_e4943.x > 0.01f)) && (_e4948.x <= 6f)) {
                                                                {
                                                                    let _e4953 = lmp;
                                                                    lm_scale = _e4953.x;
                                                                    let _e4955 = lmp;
                                                                    let _e4959 = lmp;
                                                                    if ((_e4955.y >= 0f) && (_e4959.y <= 0.5f)) {
                                                                        let _e4964 = lmp;
                                                                        ao_floor = _e4964.y;
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e4968 = flags;
                                                let _e4972 = flags;
                                                if (((_e4968 & kFlagAoMap) != 0u) && ((_e4972 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e4977 = ao_floor;
                                                        let _e4979 = ao_floor;
                                                        let _e4981 = v_uv2_1;
                                                        let _e4982 = textureSample(ao_map_tex, ao_map_smp, _e4981);
                                                        ao = (_e4977 + ((1f - _e4979) * _e4982.y));
                                                    }
                                                }
                                                let _e4986 = n_16;
                                                let _e4987 = sun_8;
                                                ndl = max(dot(_e4986, _e4987), 0f);
                                                let _e4994 = flags;
                                                is_bb_shadow = ((_e4994 & kFlagBillboard) != 0u);
                                                let _e4999 = flags;
                                                let _e5003 = flags;
                                                is_flag_cloth = (((_e4999 & kFlagAnimFlag) != 0u) && ((_e5003 & kFlagGrass) == 0u));
                                                let _e5009 = is_bb_shadow;
                                                let _e5010 = flags;
                                                is_fol_soft = (_e5009 || ((_e5010 & kFlagAnimFlag) != 0u));
                                                let _e5016 = shadow_scale;
                                                let _e5019 = is_bb_shadow;
                                                let _e5020 = ndl;
                                                let _e5027 = eye_dist;
                                                if (((_e5016 > 0.001f) && (_e5019 || (_e5020 > 0f))) && ((!(kMobileFast) || kThreeCascades) || (_e5027 < 420f))) {
                                                    {
                                                        let _e5032 = is_flag_cloth;
                                                        if _e5032 {
                                                            let _e5033 = v_position_1;
                                                            let _e5034 = up_10;
                                                            let _e5038 = sun_8;
                                                            local_73 = ((_e5033 + (_e5034 * 0.35f)) + (_e5038 * 0.25f));
                                                        } else {
                                                            let _e5042 = v_position_1;
                                                            local_73 = _e5042;
                                                        }
                                                        let _e5044 = local_73;
                                                        sh_pos = _e5044;
                                                        let _e5046 = sh_pos;
                                                        let _e5047 = is_bb_shadow;
                                                        let _e5048 = is_flag_cloth;
                                                        if (_e5047 || _e5048) {
                                                            let _e5050 = up_10;
                                                            local_74 = _e5050;
                                                        } else {
                                                            let _e5051 = n_geom;
                                                            local_74 = _e5051;
                                                        }
                                                        let _e5053 = local_74;
                                                        let _e5054 = is_bb_shadow;
                                                        let _e5056 = is_flag_cloth;
                                                        let _e5059 = blend_2;
                                                        let _e5064 = blend_2;
                                                        let _e5067 = is_bb_shadow;
                                                        let _e5069 = is_flag_cloth;
                                                        let _e5071 = eye_dist;
                                                        let _e5076 = sun_shadow(_e5046, _e5053, ((!(_e5054) && !(_e5056)) && (_e5059 != kCoverage)), (((((kWorldPassMode == 2i) || (_e5064 == kCoverage)) || _e5067) || _e5069) || (kMobileFast && (_e5071 > 24f))));
                                                        s_val = _e5076;
                                                        let _e5078 = is_flag_cloth;
                                                        if _e5078 {
                                                            let _e5081 = s_val;
                                                            local_76 = mix(0.62f, 1f, _e5081);
                                                        } else {
                                                            let _e5083 = is_fol_soft;
                                                            if _e5083 {
                                                                let _e5086 = s_val;
                                                                local_75 = mix(0.38f, 1f, _e5086);
                                                            } else {
                                                                let _e5088 = s_val;
                                                                local_75 = _e5088;
                                                            }
                                                            let _e5090 = local_75;
                                                            local_76 = _e5090;
                                                        }
                                                        let _e5092 = local_76;
                                                        raw_shade = _e5092;
                                                    }
                                                }
                                                let _e5094 = raw_shade;
                                                let _e5095 = shadow_scale;
                                                shade = mix(1f, _e5094, _e5095);
                                                let _e5098 = frame;
                                                if (_e5098.sun_color.w >= 0f) {
                                                    let _e5103 = frame;
                                                    local_77 = max(_e5103.car_light_top.w, 0.01f);
                                                } else {
                                                    local_77 = 1f;
                                                }
                                                let _e5110 = local_77;
                                                ibl_amb = _e5110;
                                                let _e5112 = flags;
                                                let _e5121 = flags;
                                                is_prop_pix = (((_e5112 & 896u) != 0u) && ((_e5121 & kFlagBillboard) == 0u));
                                                let _e5127 = is_fol_soft;
                                                let _e5128 = flags;
                                                let _e5133 = is_flag_cloth;
                                                is_veg_pix = ((_e5127 || ((_e5128 & kFlagGrass) != 0u)) && !(_e5133));
                                                let _e5137 = frame;
                                                if (_e5137.ground_color.w >= -0.5f) {
                                                    local_78 = 1f;
                                                } else {
                                                    local_78 = 0f;
                                                }
                                                let _e5146 = local_78;
                                                let _e5150 = up_10;
                                                let _e5151 = sun_8;
                                                let _e5156 = frame;
                                                day_bounce = ((_e5146 * smoothstep(-0.02f, 0.18f, dot(_e5150, _e5151))) * (1f - clamp(_e5156.sky_color.w, 0f, 1f)));
                                                let _e5165 = is_veg_pix;
                                                if _e5165 {
                                                    local_80 = 1.38f;
                                                } else {
                                                    let _e5167 = is_prop_pix;
                                                    if _e5167 {
                                                        local_79 = 1.28f;
                                                    } else {
                                                        local_79 = 1.22f;
                                                    }
                                                    let _e5171 = local_79;
                                                    local_80 = _e5171;
                                                }
                                                let _e5173 = local_80;
                                                amb_day_gain = _e5173;
                                                let _e5175 = is_prop_pix;
                                                let _e5176 = is_veg_pix;
                                                if (_e5175 || _e5176) {
                                                    let _e5179 = sky_col;
                                                    let _e5182 = gnd_col;
                                                    local_81 = ((0.72f * _e5179) + (0.28f * _e5182));
                                                } else {
                                                    let _e5185 = gnd_col;
                                                    let _e5186 = sky_col;
                                                    let _e5189 = n_16;
                                                    let _e5190 = up_10;
                                                    local_81 = mix(_e5185, _e5186, vec3((0.5f + (0.5f * dot(_e5189, _e5190)))));
                                                }
                                                let _e5197 = local_81;
                                                let _e5199 = amb_day_gain;
                                                let _e5200 = day_bounce;
                                                hemi_amb = (_e5197 * mix(1f, _e5199, _e5200));
                                                let _e5204 = draw;
                                                let _e5207 = draw;
                                                emissive_force = clamp(((_e5204.params.z - floor((_e5207.params.z + 0.01f))) / 0.45f), 0f, 1f);
                                                let _e5220 = flags;
                                                has_lm = ((_e5220 & kFlagLightMap) != 0u);
                                                let _e5225 = flags;
                                                has_em = ((_e5225 & kFlagEmissiveMap) != 0u);
                                                let _e5233 = has_lm;
                                                if _e5233 {
                                                    {
                                                        let _e5234 = frame;
                                                        let _e5237 = emissive_force;
                                                        lm_gain = max(_e5234.sky_color.w, _e5237);
                                                        let _e5240 = lm_gain;
                                                        if (_e5240 > 0.002f) {
                                                            {
                                                                let _e5243 = v_uv2_1;
                                                                let _e5244 = sample_light_map_clamp(_e5243);
                                                                let _e5246 = lm_gain;
                                                                let _e5247 = lm_scale;
                                                                lm_irrad = (_e5244.xyz * (_e5246 * _e5247));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e5250 = blend_2;
                                                let _e5252 = flags;
                                                let _e5262 = flags;
                                                is_terrain_or_road = (((_e5250 == kOpaque) && ((_e5252 & 1048588u) != 0u)) && ((_e5262 & 229424u) == 0u));
                                                let _e5277 = is_terrain_or_road;
                                                let _e5278 = v_colour_1;
                                                if (_e5277 && (_e5278.w < 0.995f)) {
                                                    let _e5283 = v_colour_1;
                                                    let _e5285 = v_colour_1;
                                                    local_82 = (_e5283.w * _e5285.w);
                                                } else {
                                                    local_82 = 1f;
                                                }
                                                let _e5290 = local_82;
                                                vcol_a_dark = _e5290;
                                                let _e5292 = t_1;
                                                let _e5294 = vcol_a_dark;
                                                albedo_shaded = (_e5292.xyz * _e5294);
                                                let _e5297 = is_prop_pix;
                                                let _e5299 = is_fol_soft;
                                                let _e5302 = shadow_scale;
                                                if ((!(_e5297) && !(_e5299)) && (_e5302 > 0.001f)) {
                                                    let _e5307 = shade;
                                                    let _e5309 = shadow_scale;
                                                    let _e5311 = shadow_ambient_tint(((1f - _e5307) * _e5309));
                                                    local_83 = _e5311;
                                                } else {
                                                    local_83 = vec3(1f);
                                                }
                                                let _e5315 = local_83;
                                                sh_amb_mod = _e5315;
                                                let _e5317 = is_veg_pix;
                                                if _e5317 {
                                                    let _e5318 = ndl;
                                                    let _e5319 = n_16;
                                                    let _e5320 = sun_8;
                                                    local_84 = mix(_e5318, clamp(((dot(_e5319, _e5320) * 0.55f) + 0.45f), 0f, 1f), 0.65f);
                                                } else {
                                                    let _e5331 = ndl;
                                                    local_84 = _e5331;
                                                }
                                                let _e5333 = local_84;
                                                ndl_eff = _e5333;
                                                let _e5335 = sun_col;
                                                let _e5338 = day_bounce;
                                                let _e5341 = ndl_eff;
                                                let _e5343 = shade;
                                                let _e5345 = hemi_amb;
                                                let _e5346 = sh_amb_mod;
                                                let _e5349 = ao;
                                                let _e5351 = lm_irrad;
                                                light = ((((((_e5335 * mix(1f, 1.18f, _e5338)) * _e5341) * _e5343) + (_e5345 * _e5346)) * _e5349) + _e5351);
                                                let _e5354 = albedo_shaded;
                                                let _e5355 = light;
                                                let _e5357 = draw;
                                                colour_4 = ((_e5354 * _e5355) * _e5357.up.w);
                                                let _e5362 = flags;
                                                is_tree_foliage = ((_e5362 & 393216u) == 393216u);
                                                let _e5372 = flags;
                                                let _e5379 = is_tree_foliage;
                                                is_foliage_sss = (((_e5372 & 262176u) != 0u) || _e5379);
                                                let _e5382 = is_foliage_sss;
                                                if _e5382 {
                                                    {
                                                        let _e5383 = up_10;
                                                        let _e5384 = sun_8;
                                                        sun_elev_fol = clamp(dot(_e5383, _e5384), 0f, 1f);
                                                        let _e5392 = sun_elev_fol;
                                                        sss_vis = smoothstep(0.02f, 0.22f, _e5392);
                                                        let _e5395 = sss_vis;
                                                        if (_e5395 > 0.001f) {
                                                            {
                                                                let _e5398 = view;
                                                                let _e5399 = sun_8;
                                                                bs_d = clamp(dot(_e5398, -(_e5399)), 0f, 1f);
                                                                let _e5406 = bs_d;
                                                                back_scatter = pow(_e5406, 1.8f);
                                                                let _e5410 = n_16;
                                                                let _e5412 = sun_8;
                                                                rim_wrap = clamp(((dot(-(_e5410), _e5412) * 0.5f) + 0.5f), 0f, 1f);
                                                                let _e5422 = flags;
                                                                if ((_e5422 & kFlagBillboard) != 0u) {
                                                                    local_85 = 0.92f;
                                                                } else {
                                                                    local_85 = 1.02f;
                                                                }
                                                                let _e5429 = local_85;
                                                                let _e5430 = sss_vis;
                                                                sss_gain = (_e5429 * _e5430);
                                                                let _e5433 = t_1;
                                                                let _e5439 = frame;
                                                                let _e5444 = sun_col;
                                                                let _e5446 = back_scatter;
                                                                let _e5449 = rim_wrap;
                                                                let _e5456 = shade;
                                                                let _e5459 = sss_gain;
                                                                let _e5461 = ao;
                                                                fol_sss = ((((((_e5433.xyz * (vec3<f32>(1.28f, 1.1f, 0.76f) * _e5439.mat_foliage_water.xyz)) * _e5444) * ((_e5446 * 0.58f) + (_e5449 * 0.42f))) * mix(0.6f, 1f, _e5456)) * _e5459) * _e5461);
                                                                let _e5464 = colour_4;
                                                                let _e5465 = fol_sss;
                                                                let _e5466 = draw;
                                                                colour_4 = (_e5464 + (_e5465 * _e5466.up.w));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e5479 = flags;
                                                let _e5484 = flags;
                                                is_road_pix = (((kWorldPassMode != 2i) && ((_e5479 & kFlagRoad) != 0u)) && ((_e5484 & kFlagBillboard) == 0u));
                                                let _e5490 = is_road_pix;
                                                if _e5490 {
                                                    {
                                                        let _e5492 = t_1;
                                                        inv_b = (1f / max(_e5492.z, 0.02f));
                                                        let _e5498 = t_1;
                                                        let _e5500 = inv_b;
                                                        rb_ratio = (_e5498.x * _e5500);
                                                        let _e5503 = t_1;
                                                        let _e5505 = inv_b;
                                                        gb_ratio = (_e5503.y * _e5505);
                                                        let _e5508 = t_1;
                                                        let _e5510 = t_1;
                                                        rg_ratio = (_e5508.x / max(_e5510.y, 0.02f));
                                                        let _e5518 = rb_ratio;
                                                        let _e5522 = gb_ratio;
                                                        let _e5528 = rg_ratio;
                                                        ochre_mask = ((smoothstep(1.3f, 1.85f, _e5518) * smoothstep(1.1f, 1.42f, _e5522)) * (1f - smoothstep(1.75f, 2.35f, _e5528)));
                                                        let _e5533 = has_real_spec;
                                                        if _e5533 {
                                                            let _e5534 = ochre_mask;
                                                            local_86 = (_e5534 * 0.78f);
                                                        } else {
                                                            let _e5537 = ochre_mask;
                                                            local_86 = _e5537;
                                                        }
                                                        let _e5539 = local_86;
                                                        dirt_road = _e5539;
                                                        let _e5543 = dirt_road;
                                                        road_asphalt_w = (1f - (0.86f * _e5543));
                                                        let _e5549 = layer_b_w;
                                                        let _e5553 = layer_c_w;
                                                        let _e5556 = road_asphalt_w;
                                                        road_layer_spec = ((mix(1f, 0.4f, _e5549) * mix(1f, 0.26f, _e5553)) * _e5556);
                                                        let _e5560 = layer_b_w;
                                                        let _e5564 = layer_c_w;
                                                        let _e5569 = dirt_road;
                                                        road_layer_gloss = ((mix(1f, 0.34f, _e5560) * mix(1f, 0.22f, _e5564)) * mix(1f, 0.25f, _e5569));
                                                        if kEnableSsr {
                                                            let _e5574 = spec_mask;
                                                            let _e5577 = road_spec_mod;
                                                            let _e5579 = road_layer_spec;
                                                            surf_gloss = clamp((((0.18f + (0.24f * _e5574)) * _e5577) * _e5579), 0.02f, 0.44f);
                                                        }
                                                        let _e5587 = up_10;
                                                        let _e5588 = sun_8;
                                                        let _e5592 = frame;
                                                        road_day = (smoothstep(-0.04f, 0.16f, dot(_e5587, _e5588)) * (1f - clamp(_e5592.sky_color.w, 0f, 1f)));
                                                        let _e5601 = road_day;
                                                        if (_e5601 > 0.001f) {
                                                            {
                                                                let _e5604 = n_16;
                                                                let _e5605 = view;
                                                                nv_road = clamp(dot(_e5604, _e5605), 0f, 1f);
                                                                let _e5611 = view;
                                                                let _e5613 = n_16;
                                                                road_refl_dir = reflect(-(_e5611), _e5613);
                                                                let _e5616 = road_refl_dir;
                                                                let _e5617 = sun_8;
                                                                rs_dot = max(dot(_e5616, _e5617), 0f);
                                                                let _e5622 = rs_dot;
                                                                let _e5623 = rs_dot;
                                                                rs2_ = (_e5622 * _e5623);
                                                                if kMobileFast {
                                                                    let _e5626 = rs2_;
                                                                    let _e5627 = rs2_;
                                                                    local_87 = (_e5626 * _e5627);
                                                                } else {
                                                                    let _e5629 = rs_dot;
                                                                    local_87 = pow(_e5629, 4.5f);
                                                                }
                                                                let _e5633 = local_87;
                                                                road_sun_align = _e5633;
                                                                let _e5635 = gnd_col;
                                                                let _e5636 = sky_col;
                                                                let _e5640 = ibl_amb;
                                                                let _e5644 = frame;
                                                                let _e5650 = frame;
                                                                let _e5655 = sun_col;
                                                                let _e5659 = road_sun_align;
                                                                road_env_col = mix((((mix(_e5635, _e5636, vec3(0.58f)) * _e5640) * 1.05f) + (_e5644.fog_color.xyz * 0.2f)), max((_e5650.fog_scatter.xyz * 1.35f), (_e5655 * 0.85f)), vec3(_e5659));
                                                                let _e5664 = nv_road;
                                                                omv_rd = (1f - _e5664);
                                                                let _e5667 = omv_rd;
                                                                let _e5668 = omv_rd;
                                                                omv_rd2_ = (_e5667 * _e5668);
                                                                let _e5673 = omv_rd2_;
                                                                let _e5674 = omv_rd2_;
                                                                let _e5678 = road_layer_spec;
                                                                let _e5680 = road_spec_mod;
                                                                let _e5684 = shade;
                                                                let _e5687 = ao;
                                                                let _e5689 = road_day;
                                                                road_env_fres = ((((((0.02f + (0.13f * (_e5673 * _e5674))) * _e5678) * _e5680) * mix(0.2f, 1f, _e5684)) * _e5687) * _e5689);
                                                                let _e5692 = colour_4;
                                                                let _e5693 = road_env_col;
                                                                let _e5694 = road_env_fres;
                                                                let _e5696 = draw;
                                                                colour_4 = (_e5692 + ((_e5693 * _e5694) * _e5696.up.w));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e5705 = refl_strength;
                                                let _e5709 = flags;
                                                if (((kWorldPassMode != 2i) && (_e5705 > 0.01f)) && ((_e5709 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e5716 = spec_mask;
                                                        refl_mask = mix(0.75f, 1f, sqrt(clamp(_e5716, 0f, 1f)));
                                                        let _e5722 = is_road_pix;
                                                        if (kEnableSsr && !(_e5722)) {
                                                            let _e5727 = refl_mask;
                                                            surf_gloss = clamp((0.32f + (0.36f * _e5727)), 0.3f, 0.68f);
                                                        }
                                                        let _e5733 = n_16;
                                                        let _e5734 = view;
                                                        nv_r = clamp(dot(_e5733, _e5734), 0f, 1f);
                                                        let _e5740 = view;
                                                        let _e5742 = n_16;
                                                        r_dir_1 = reflect(-(_e5740), _e5742);
                                                        let _e5745 = r_dir_1;
                                                        let _e5746 = up_10;
                                                        r_up_1 = dot(_e5745, _e5746);
                                                        let _e5749 = r_up_1;
                                                        if (_e5749 < 0.04f) {
                                                            let _e5752 = r_dir_1;
                                                            let _e5753 = up_10;
                                                            let _e5755 = r_up_1;
                                                            r_dir_1 = normalize((_e5752 + (_e5753 * (0.04f - _e5755))));
                                                        }
                                                        let _e5762 = refl_strength;
                                                        refl_mip = mix(2.5f, 1.2f, clamp((_e5762 * 0.45f), 0f, 1f));
                                                        let _e5770 = frame;
                                                        if (_e5770.shadow_far_bias.z > 0.5f) {
                                                            let _e5775 = r_dir_1;
                                                            let _e5776 = render_to_game_dir(_e5775);
                                                            let _e5777 = refl_mip;
                                                            let _e5778 = textureSampleLevel(environment_tex, environment_smp, _e5776, _e5777);
                                                            let _e5781 = sanitize_hdr(_e5778.xyz, 32f);
                                                            local_88 = _e5781;
                                                        } else {
                                                            let _e5782 = gnd_col;
                                                            let _e5783 = sky_col;
                                                            let _e5787 = r_dir_1;
                                                            let _e5788 = up_10;
                                                            let _e5793 = ibl_amb;
                                                            local_88 = (mix(_e5782, _e5783, vec3(smoothstep(-0.08f, 0.35f, dot(_e5787, _e5788)))) * _e5793);
                                                        }
                                                        let _e5796 = local_88;
                                                        env_refl = _e5796;
                                                        let _e5798 = n_16;
                                                        let _e5799 = up_10;
                                                        up_fac = clamp(((dot(_e5798, _e5799) * 0.5f) + 0.5f), 0f, 1f);
                                                        let _e5809 = gnd_col;
                                                        let _e5810 = sky_col;
                                                        let _e5813 = up_fac;
                                                        let _e5818 = ibl_amb;
                                                        bounce_floor = ((mix(_e5809, _e5810, vec3((0.25f + (0.55f * _e5813)))) * _e5818) * 0.72f);
                                                        let _e5823 = env_refl;
                                                        let _e5824 = bounce_floor;
                                                        env_refl = max(_e5823, _e5824);
                                                        let _e5827 = nv_r;
                                                        omv_r = (1f - _e5827);
                                                        let _e5832 = omv_r;
                                                        let _e5833 = omv_r;
                                                        let _e5835 = omv_r;
                                                        let _e5839 = refl_mask;
                                                        let _e5841 = refl_strength;
                                                        fres_refl = (((0.15f + (0.65f * ((_e5832 * _e5833) * _e5835))) * _e5839) * clamp((_e5841 * 0.42f), 0.18f, 0.88f));
                                                        let _e5849 = hemi_amb;
                                                        let _e5852 = up_fac;
                                                        let _e5856 = refl_mask;
                                                        satin_sheen = ((_e5849 * (0.07f + (0.08f * _e5852))) * _e5856);
                                                        let _e5859 = colour_4;
                                                        let _e5860 = env_refl;
                                                        let _e5861 = fres_refl;
                                                        let _e5865 = shade;
                                                        let _e5868 = satin_sheen;
                                                        let _e5870 = ao;
                                                        let _e5872 = draw;
                                                        colour_4 = (_e5859 + (((((_e5860 * _e5861) * mix(0.62f, 1f, _e5865)) + _e5868) * _e5870) * _e5872.up.w));
                                                    }
                                                }
                                                let _e5877 = ndl;
                                                let _e5880 = flags;
                                                if ((_e5877 > 0f) && ((_e5880 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e5885 = n_16;
                                                        n_hp = _e5885;
                                                        let _e5887 = view;
                                                        v_hp = _e5887;
                                                        let _e5889 = sun_8;
                                                        s_hp = _e5889;
                                                        let _e5891 = v_hp;
                                                        let _e5892 = s_hp;
                                                        let _e5893 = safe_half_vec(_e5891, _e5892);
                                                        h_v = _e5893;
                                                        let _e5895 = n_hp;
                                                        let _e5896 = v_hp;
                                                        nv_s = clamp(dot(_e5895, _e5896), 0f, 1f);
                                                        let _e5903 = nv_s;
                                                        omv_s = (1f - _e5903);
                                                        let _e5906 = omv_s;
                                                        let _e5907 = omv_s;
                                                        omv_s2_ = (_e5906 * _e5907);
                                                        let _e5910 = is_road_pix;
                                                        if _e5910 {
                                                            {
                                                                let _e5911 = frame;
                                                                if (_e5911.track_road_rotor.x > 0.01f) {
                                                                    let _e5916 = frame;
                                                                    local_89 = _e5916.track_road_rotor.x;
                                                                } else {
                                                                    local_89 = 0.6f;
                                                                }
                                                                let _e5921 = local_89;
                                                                road_spec_scale = _e5921;
                                                                let _e5923 = frame;
                                                                if (_e5923.track_road_rotor.y >= 4f) {
                                                                    let _e5928 = frame;
                                                                    local_90 = _e5928.track_road_rotor.y;
                                                                } else {
                                                                    local_90 = 24f;
                                                                }
                                                                let _e5933 = local_90;
                                                                road_gloss = _e5933;
                                                                let _e5935 = flags;
                                                                if ((_e5935 & 16400u) == 0u) {
                                                                    {
                                                                        let _e5942 = draw;
                                                                        rp = unpack2x16float(bitcast<u32>(_e5942.params.w));
                                                                        let _e5948 = rp;
                                                                        let _e5952 = rp;
                                                                        let _e5957 = rp;
                                                                        let _e5962 = rp;
                                                                        if ((((_e5948.x > 0.01f) && (_e5952.x <= 4f)) && (_e5957.y >= 4f)) && (_e5962.y <= 256f)) {
                                                                            {
                                                                                let _e5967 = rp;
                                                                                road_spec_scale = _e5967.x;
                                                                                let _e5969 = rp;
                                                                                road_gloss = _e5969.y;
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                                let _e5971 = road_spec_scale;
                                                                let _e5972 = frame;
                                                                road_spec_scale = (_e5971 * clamp(_e5972.track_road_rotor.z, 0.1f, 3f));
                                                                if kMobileFast {
                                                                    local_91 = 48f;
                                                                } else {
                                                                    local_91 = 96f;
                                                                }
                                                                let _e5982 = local_91;
                                                                let _e5984 = eye_dist;
                                                                aa_gloss_cap = mix(_e5982, 18f, clamp((_e5984 / 90f), 0f, 1f));
                                                                let _e5992 = road_gloss;
                                                                let _e5993 = road_layer_gloss;
                                                                let _e5997 = aa_gloss_cap;
                                                                eff_gloss = min(max((_e5992 * _e5993), 6f), _e5997);
                                                                if kMobileFast {
                                                                    let _e6002 = omv_s2_;
                                                                    let _e6003 = omv_s2_;
                                                                    local_92 = (_e6002 * _e6003);
                                                                } else {
                                                                    let _e6005 = omv_s;
                                                                    local_92 = pow(_e6005, 3.5f);
                                                                }
                                                                let _e6009 = local_92;
                                                                fres_r = (0.05f + (0.42f * _e6009));
                                                                let _e6013 = n_hp;
                                                                let _e6014 = h_v;
                                                                nh_r = clamp(dot(_e6013, _e6014), 0f, 1f);
                                                                let _e6020 = nh_r;
                                                                let _e6021 = nh_r;
                                                                nh_r2_ = (_e6020 * _e6021);
                                                                let _e6026 = ndl;
                                                                let _e6030 = ndl;
                                                                road_sun_vis = (smoothstep(0f, 0.14f, _e6026) * mix(0.55f, 1f, _e6030));
                                                                if kMobileFast {
                                                                    let _e6034 = nh_r2_;
                                                                    let _e6035 = nh_r2_;
                                                                    local_93 = (_e6034 * _e6035);
                                                                } else {
                                                                    let _e6037 = nh_r;
                                                                    let _e6038 = eff_gloss;
                                                                    let _e6043 = safe_spec_pow(_e6037, max((_e6038 * 0.18f), 3.5f));
                                                                    local_93 = _e6043;
                                                                }
                                                                let _e6045 = local_93;
                                                                broad_spec = _e6045;
                                                                let _e6047 = nh_r;
                                                                let _e6048 = eff_gloss;
                                                                let _e6049 = safe_spec_pow(_e6047, _e6048);
                                                                let _e6052 = broad_spec;
                                                                let _e6056 = road_spec_scale;
                                                                let _e6060 = road_layer_spec;
                                                                let _e6062 = fres_r;
                                                                let _e6064 = spec_mask;
                                                                let _e6066 = road_spec_mod;
                                                                let _e6068 = road_sun_vis;
                                                                let _e6070 = shade;
                                                                spec_r = (((((((((_e6049 * 0.68f) + (_e6052 * 0.26f)) * (_e6056 / 0.72f)) * _e6060) * _e6062) * _e6064) * _e6066) * _e6068) * _e6070);
                                                                let _e6073 = spec_r;
                                                                if kMobileFast {
                                                                    local_94 = 1.15f;
                                                                } else {
                                                                    local_94 = 2.2f;
                                                                }
                                                                let _e6077 = local_94;
                                                                spec_r = min(_e6073, _e6077);
                                                                let _e6079 = colour_4;
                                                                let _e6080 = sun_col;
                                                                let _e6081 = spec_r;
                                                                let _e6084 = draw;
                                                                colour_4 = (_e6079 + ((_e6080 * f32(_e6081)) * _e6084.up.w));
                                                            }
                                                        } else {
                                                            let _e6091 = refl_strength;
                                                            if ((kWorldPassMode != 2i) && (_e6091 > 0.01f)) {
                                                                {
                                                                    let _e6095 = n_hp;
                                                                    let _e6096 = h_v;
                                                                    nh_g = clamp(dot(_e6095, _e6096), 0f, 1f);
                                                                    let _e6104 = omv_s2_;
                                                                    let _e6105 = omv_s;
                                                                    fres_g = (0.14f + (0.48f * (_e6104 * _e6105)));
                                                                    let _e6110 = nh_g;
                                                                    let _e6112 = safe_spec_pow(_e6110, 6.5f);
                                                                    let _e6115 = nh_g;
                                                                    let _e6117 = safe_spec_pow(_e6115, 36f);
                                                                    let _e6121 = fres_g;
                                                                    let _e6123 = refl_mask;
                                                                    let _e6125 = ndl;
                                                                    let _e6127 = shade;
                                                                    spec_g = ((((((_e6112 * 0.42f) + (_e6117 * 0.48f)) * _e6121) * _e6123) * _e6125) * _e6127);
                                                                    let _e6130 = colour_4;
                                                                    let _e6131 = sun_col;
                                                                    let _e6132 = spec_g;
                                                                    let _e6135 = draw;
                                                                    colour_4 = (_e6130 + ((_e6131 * f32(_e6132)) * _e6135.up.w));
                                                                }
                                                            } else {
                                                                let _e6140 = has_real_spec;
                                                                if _e6140 {
                                                                    {
                                                                        let _e6142 = t_1;
                                                                        inv_bt = (1f / max(_e6142.z, 0.02f));
                                                                        let _e6150 = t_1;
                                                                        let _e6152 = inv_bt;
                                                                        let _e6157 = t_1;
                                                                        let _e6159 = inv_bt;
                                                                        let _e6166 = t_1;
                                                                        let _e6168 = t_1;
                                                                        ochre_t = ((smoothstep(1.3f, 1.85f, (_e6150.x * _e6152)) * smoothstep(1.1f, 1.42f, (_e6157.y * _e6159))) * (1f - smoothstep(1.75f, 2.35f, (_e6166.x / max(_e6168.y, 0.02f)))));
                                                                        let _e6179 = ochre_t;
                                                                        matte_soil = mix(1f, 0.52f, _e6179);
                                                                        let _e6184 = layer_b_w;
                                                                        let _e6188 = layer_c_w;
                                                                        let _e6191 = matte_soil;
                                                                        terrain_layer_spec = ((mix(1f, 0.5f, _e6184) * mix(1f, 0.36f, _e6188)) * _e6191);
                                                                        let _e6196 = layer_b_w;
                                                                        let _e6199 = layer_c_w;
                                                                        let _e6209 = ochre_t;
                                                                        terrain_layer_gloss = (mix(14f, 8f, clamp(((_e6196 * 0.72f) + (_e6199 * 0.88f)), 0f, 1f)) * mix(1f, 0.45f, _e6209));
                                                                        if kEnableSsr {
                                                                            let _e6215 = spec_mask;
                                                                            let _e6218 = terrain_layer_spec;
                                                                            surf_gloss = clamp(((0.05f + (0.08f * _e6215)) * _e6218), 0f, 0.13f);
                                                                        }
                                                                        let _e6225 = omv_s2_;
                                                                        let _e6226 = omv_s2_;
                                                                        fres = (0.03f + (0.12f * (_e6225 * _e6226)));
                                                                        let _e6231 = n_hp;
                                                                        let _e6232 = h_v;
                                                                        let _e6234 = terrain_layer_gloss;
                                                                        let _e6235 = safe_spec_pow(dot(_e6231, _e6232), _e6234);
                                                                        let _e6236 = fres;
                                                                        let _e6238 = spec_mask;
                                                                        let _e6240 = terrain_layer_spec;
                                                                        let _e6242 = ndl;
                                                                        let _e6244 = shade;
                                                                        spec = ((((((_e6235 * _e6236) * _e6238) * _e6240) * _e6242) * _e6244) * 0.22f);
                                                                        let _e6249 = colour_4;
                                                                        let _e6250 = sun_col;
                                                                        let _e6251 = spec;
                                                                        let _e6254 = draw;
                                                                        colour_4 = (_e6249 + ((_e6250 * f32(_e6251)) * _e6254.up.w));
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                if kMobileFast {
                                                    if (kWorldPassMode == 2i) {
                                                        local_95 = 2i;
                                                    } else {
                                                        local_95 = 4i;
                                                    }
                                                    let _e6264 = local_95;
                                                    local_96 = _e6264;
                                                } else {
                                                    local_96 = 24i;
                                                }
                                                let _e6267 = local_96;
                                                hl_cap = _e6267;
                                                let _e6269 = headlights;
                                                let _e6275 = hl_cap;
                                                hl_count = min(i32((_e6269.count_night.x + 0.5f)), _e6275);
                                                let _e6278 = headlights;
                                                hl_night = _e6278.count_night.y;
                                                if (kWorldPassMode == 2i) {
                                                    local_97 = 42f;
                                                } else {
                                                    local_97 = 75f;
                                                }
                                                let _e6287 = local_97;
                                                hl_max_dist = _e6287;
                                                let _e6292 = hl_count;
                                                let _e6296 = hl_night;
                                                if kMobileFast {
                                                    local_98 = 0.02f;
                                                } else {
                                                    local_98 = 0.004f;
                                                }
                                                let _e6300 = local_98;
                                                let _e6304 = eye_dist;
                                                let _e6305 = hl_max_dist;
                                                let _e6307 = flags;
                                                if ((((!(kEnvProbe) && !(kWorldDayOnly)) && (_e6292 > 0i)) && (_e6296 > _e6300)) && (!(kMobileFast) || ((_e6304 < _e6305) && ((_e6307 & kFlagBillboard) == 0u)))) {
                                                    {
                                                        loop {
                                                            let _e6319 = i_6;
                                                            let _e6320 = hl_count;
                                                            if !((_e6319 < _e6320)) {
                                                                break;
                                                            }
                                                            {
                                                                let _e6326 = i_6;
                                                                let _e6329 = headlights.beams[_e6326];
                                                                origin_2 = _e6329.origin_range.xyz;
                                                                let _e6333 = i_6;
                                                                let _e6336 = headlights.beams[_e6333];
                                                                range_2 = _e6336.origin_range.w;
                                                                let _e6340 = v_position_1;
                                                                let _e6341 = origin_2;
                                                                to_p_2 = (_e6340 - _e6341);
                                                                let _e6344 = to_p_2;
                                                                let _e6345 = to_p_2;
                                                                d2_2 = dot(_e6344, _e6345);
                                                                let _e6348 = d2_2;
                                                                let _e6349 = range_2;
                                                                let _e6350 = range_2;
                                                                let _e6353 = d2_2;
                                                                if ((_e6348 >= (_e6349 * _e6350)) || (_e6353 < 0.04f)) {
                                                                    continue;
                                                                }
                                                                let _e6357 = i_6;
                                                                let _e6360 = headlights.beams[_e6357];
                                                                bdir_1 = _e6360.dir_power.xyz;
                                                                let _e6364 = to_p_2;
                                                                let _e6365 = bdir_1;
                                                                fwd_dot = dot(_e6364, _e6365);
                                                                let _e6368 = fwd_dot;
                                                                if (_e6368 <= 0.15f) {
                                                                    continue;
                                                                }
                                                                let _e6371 = i_6;
                                                                let _e6374 = headlights.beams[_e6371];
                                                                let _e6376 = v_position_1;
                                                                c_16 = (_e6374.proj * vec4<f32>(_e6376.x, _e6376.y, _e6376.z, 1f));
                                                                let _e6384 = c_16;
                                                                if (_e6384.w <= 0.05f) {
                                                                    continue;
                                                                }
                                                                let _e6388 = c_16;
                                                                let _e6390 = c_16;
                                                                buv_2 = (((_e6388.xy / vec2(_e6390.w)) * 0.5f) + vec2(0.5f));
                                                                let _e6400 = buv_2;
                                                                let _e6404 = buv_2;
                                                                let _e6409 = buv_2;
                                                                let _e6414 = buv_2;
                                                                if ((((_e6400.x <= 0f) || (_e6404.x >= 1f)) || (_e6409.y <= 0f)) || (_e6414.y >= 1f)) {
                                                                    continue;
                                                                }
                                                                let _e6419 = buv_2;
                                                                let _e6420 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e6419);
                                                                ck_2 = _e6420;
                                                                let _e6422 = ck_2;
                                                                let _e6424 = ck_2;
                                                                let _e6427 = ck_2;
                                                                let _e6430 = ck_2;
                                                                pattern_1 = (max(max(_e6422.x, _e6424.y), _e6427.z) * max(_e6430.w, 0.25f));
                                                                let _e6436 = d2_2;
                                                                dist_2 = sqrt(_e6436);
                                                                let _e6440 = dist_2;
                                                                let _e6441 = range_2;
                                                                att_2 = pow(clamp((1f - (_e6440 / _e6441)), 0f, 1f), 1.42f);
                                                                let _e6452 = buv_2;
                                                                let _e6458 = buv_2;
                                                                let _e6465 = buv_2;
                                                                let _e6472 = buv_2;
                                                                edge_2 = (((smoothstep(0f, 0.16f, _e6452.x) * (1f - smoothstep(0.84f, 1f, _e6458.x))) * smoothstep(0f, 0.14f, _e6465.y)) * (1f - smoothstep(0.86f, 1f, _e6472.y)));
                                                                let _e6478 = n_16;
                                                                let _e6479 = to_p_2;
                                                                let _e6481 = dist_2;
                                                                nl_hl_2 = dot(_e6478, vec3<f32>((-(_e6479) / vec3(_e6481))));
                                                                let _e6490 = nl_hl_2;
                                                                let _e6494 = nl_hl_2;
                                                                facing_2 = (smoothstep(-0.05f, 0.04f, _e6490) * mix(0.32f, 1f, clamp(_e6494, 0f, 1f)));
                                                                let _e6501 = hl_sum;
                                                                let _e6502 = i_6;
                                                                let _e6505 = headlights.beams[_e6502];
                                                                let _e6513 = pattern_1;
                                                                let _e6515 = att_2;
                                                                let _e6517 = edge_2;
                                                                let _e6519 = facing_2;
                                                                let _e6521 = i_6;
                                                                let _e6524 = headlights.beams[_e6521];
                                                                hl_sum = (_e6501 + ((((((_e6505.color.xyz * vec3<f32>(1f, 0.98f, 0.94f)) * _e6513) * _e6515) * _e6517) * _e6519) * _e6524.dir_power.w));
                                                            }
                                                            continuing {
                                                                let _e6323 = i_6;
                                                                i_6 = (_e6323 + 1i);
                                                            }
                                                        }
                                                        let _e6529 = hl_sum;
                                                        let _e6532 = hl_sum;
                                                        hl_sum = (_e6529 / (vec3(1f) + (_e6532 * 0.14f)));
                                                        let _e6537 = is_road_pix;
                                                        if _e6537 {
                                                            let _e6538 = hl_sum;
                                                            let _e6540 = road_layer_spec;
                                                            let _e6542 = road_spec_mod;
                                                            let _e6544 = spec_mask;
                                                            local_99 = (_e6538 * (((0.12f * _e6540) * _e6542) * max(_e6544, 0.35f)));
                                                        } else {
                                                            local_99 = vec3(0f);
                                                        }
                                                        let _e6552 = local_99;
                                                        hl_road_spec = _e6552;
                                                        let _e6554 = colour_4;
                                                        let _e6555 = albedo_shaded;
                                                        let _e6556 = hl_sum;
                                                        let _e6558 = hl_road_spec;
                                                        let _e6560 = hl_night;
                                                        let _e6562 = draw;
                                                        colour_4 = (_e6554 + ((((_e6555 * _e6556) + _e6558) * _e6560) * _e6562.up.w));
                                                    }
                                                }
                                                if kMobileFast {
                                                    local_100 = 2i;
                                                } else {
                                                    local_100 = 6i;
                                                }
                                                let _e6570 = local_100;
                                                dyn_cap = _e6570;
                                                let _e6572 = frame;
                                                let _e6579 = dyn_cap;
                                                dyn_count = clamp(i32((_e6572.dyn_light_meta.x + 0.5f)), 0i, _e6579);
                                                let _e6585 = dyn_count;
                                                let _e6589 = flags;
                                                if (((!(kEnvProbe) && !(kWorldDayOnly)) && (_e6585 > 0i)) && ((_e6589 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e6600 = is_road_pix;
                                                        if _e6600 {
                                                            local_101 = 24f;
                                                        } else {
                                                            local_101 = 14f;
                                                        }
                                                        let _e6604 = local_101;
                                                        w_spec_pow = _e6604;
                                                        let _e6606 = is_road_pix;
                                                        if _e6606 {
                                                            let _e6608 = road_layer_spec;
                                                            let _e6610 = road_spec_mod;
                                                            let _e6612 = spec_mask;
                                                            local_104 = (((0.28f * _e6608) * _e6610) * _e6612);
                                                        } else {
                                                            let _e6614 = refl_strength;
                                                            if (_e6614 > 0.01f) {
                                                                let _e6618 = refl_mask;
                                                                local_103 = (0.35f * _e6618);
                                                            } else {
                                                                let _e6620 = has_real_spec;
                                                                if _e6620 {
                                                                    let _e6622 = spec_mask;
                                                                    local_102 = (0.12f * _e6622);
                                                                } else {
                                                                    local_102 = 0f;
                                                                }
                                                                let _e6626 = local_102;
                                                                local_103 = _e6626;
                                                            }
                                                            let _e6628 = local_103;
                                                            local_104 = _e6628;
                                                        }
                                                        let _e6630 = local_104;
                                                        w_spec_gain = _e6630;
                                                        let _e6632 = frame;
                                                        if (_e6632.ground_color.w >= -0.5f) {
                                                            local_105 = 1f;
                                                        } else {
                                                            local_105 = 0f;
                                                        }
                                                        let _e6641 = local_105;
                                                        let _e6644 = up_10;
                                                        let _e6645 = sun_8;
                                                        let _e6650 = frame;
                                                        day_sun_w = ((_e6641 * smoothstep(0.06f, 0.3f, dot(_e6644, _e6645))) * (1f - clamp(_e6650.sky_color.w, 0f, 1f)));
                                                        loop {
                                                            let _e6661 = i_7;
                                                            let _e6662 = dyn_count;
                                                            if !((_e6661 < _e6662)) {
                                                                break;
                                                            }
                                                            {
                                                                let _e6668 = i_7;
                                                                let _e6671 = frame.dyn_light_pos[_e6668];
                                                                lpos = _e6671.xyz;
                                                                let _e6674 = i_7;
                                                                let _e6677 = frame.dyn_light_pos[_e6674];
                                                                radius = max(_e6677.w, 0.5f);
                                                                let _e6682 = lpos;
                                                                let _e6683 = v_position_1;
                                                                to_l = (_e6682 - _e6683);
                                                                let _e6686 = to_l;
                                                                let _e6687 = to_l;
                                                                d2_3 = dot(_e6686, _e6687);
                                                                let _e6690 = radius;
                                                                let _e6691 = radius;
                                                                r2_ = (_e6690 * _e6691);
                                                                let _e6694 = d2_3;
                                                                let _e6695 = r2_;
                                                                let _e6697 = d2_3;
                                                                if ((_e6694 >= _e6695) || (_e6697 < 0.0001f)) {
                                                                    continue;
                                                                }
                                                                let _e6701 = d2_3;
                                                                dist_3 = sqrt(_e6701);
                                                                let _e6704 = to_l;
                                                                let _e6705 = dist_3;
                                                                L = vec3<f32>((_e6704 / vec3(_e6705)));
                                                                let _e6710 = n_16;
                                                                let _e6711 = L;
                                                                ndl_l = max(dot(_e6710, _e6711), 0f);
                                                                let _e6716 = ndl_l;
                                                                if (_e6716 <= 0.001f) {
                                                                    continue;
                                                                }
                                                                let _e6719 = d2_3;
                                                                let _e6720 = r2_;
                                                                ratio = f32((_e6719 / _e6720));
                                                                let _e6725 = ratio;
                                                                let _e6726 = ratio;
                                                                win = clamp((1f - (_e6725 * _e6726)), 0f, 1f);
                                                                let _e6733 = win;
                                                                let _e6734 = win;
                                                                let _e6738 = d2_3;
                                                                att_3 = ((_e6733 * _e6734) / f32((1f + (0.28f * _e6738))));
                                                                let _e6744 = i_7;
                                                                let _e6747 = frame.dyn_light_col[_e6744];
                                                                raw_lc = _e6747.xyz;
                                                                let _e6750 = raw_lc;
                                                                let _e6752 = raw_lc;
                                                                let _e6757 = raw_lc;
                                                                let _e6759 = raw_lc;
                                                                is_red_brake = ((_e6750.x > (_e6752.y * 4.5f)) && (_e6757.x > (_e6759.z * 6f)));
                                                                let _e6766 = is_red_brake;
                                                                if _e6766 {
                                                                    let _e6769 = day_sun_w;
                                                                    local_106 = mix(1f, 0.05f, _e6769);
                                                                } else {
                                                                    let _e6773 = day_sun_w;
                                                                    local_106 = mix(1f, 0.65f, _e6773);
                                                                }
                                                                let _e6776 = local_106;
                                                                dyn_day_atten = _e6776;
                                                                let _e6778 = raw_lc;
                                                                let _e6779 = att_3;
                                                                let _e6780 = dyn_day_atten;
                                                                lcol = (_e6778 * (_e6779 * _e6780));
                                                                let _e6784 = dyn_diff;
                                                                let _e6785 = lcol;
                                                                let _e6786 = ndl_l;
                                                                dyn_diff = (_e6784 + (_e6785 * _e6786));
                                                                let _e6790 = w_spec_gain;
                                                                if (!(kMobileFast) && (_e6790 > 0.005f)) {
                                                                    {
                                                                        let _e6794 = L;
                                                                        let _e6795 = view;
                                                                        let _e6796 = safe_half_vec(_e6794, _e6795);
                                                                        H_l = _e6796;
                                                                        let _e6798 = n_16;
                                                                        let _e6799 = H_l;
                                                                        nh_l = clamp(dot(_e6798, _e6799), 0f, 1f);
                                                                        let _e6805 = i_7;
                                                                        let _e6808 = frame.dyn_light_col[_e6805];
                                                                        spec_s = max(_e6808.w, 0f);
                                                                        let _e6813 = dyn_spec;
                                                                        let _e6814 = lcol;
                                                                        let _e6815 = nh_l;
                                                                        let _e6816 = w_spec_pow;
                                                                        let _e6817 = safe_spec_pow(_e6815, _e6816);
                                                                        let _e6820 = w_spec_gain;
                                                                        let _e6821 = ndl_l;
                                                                        let _e6823 = spec_s;
                                                                        dyn_spec = (_e6813 + ((_e6814 * f32(_e6817)) * ((_e6820 * _e6821) * _e6823)));
                                                                    }
                                                                }
                                                            }
                                                            continuing {
                                                                let _e6665 = i_7;
                                                                i_7 = (_e6665 + 1i);
                                                            }
                                                        }
                                                        let _e6827 = colour_4;
                                                        let _e6828 = albedo_shaded;
                                                        let _e6829 = dyn_diff;
                                                        let _e6831 = dyn_spec;
                                                        let _e6833 = ao;
                                                        let _e6835 = draw;
                                                        colour_4 = (_e6827 + ((((_e6828 * _e6829) + _e6831) * _e6833) * _e6835.up.w));
                                                    }
                                                }
                                                let _e6840 = has_em;
                                                if _e6840 {
                                                    {
                                                        let _e6841 = v_emissive_thresh_1;
                                                        let _e6844 = v_emissive_thresh_1;
                                                        let _e6847 = frame;
                                                        lit_flag = smoothstep((_e6841 - 0.04f), (_e6844 + 0.04f), _e6847.sky_color.w);
                                                        let _e6852 = lit_flag;
                                                        let _e6853 = emissive_force;
                                                        em_gain = max(_e6852, _e6853);
                                                        let _e6856 = em_gain;
                                                        if (_e6856 > 0.002f) {
                                                            {
                                                                let _e6859 = v_uv0_1;
                                                                let _e6860 = draw;
                                                                em_uv_1 = (_e6859 * _e6860.tint.xy);
                                                                let _e6865 = has_lm;
                                                                if _e6865 {
                                                                    let _e6866 = em_uv_1;
                                                                    let _e6867 = textureSample(layer_c_tex, layer_c_smp, _e6866);
                                                                    local_107 = _e6867.xyz;
                                                                } else {
                                                                    let _e6869 = em_uv_1;
                                                                    let _e6870 = textureSample(light_map_tex, light_map_smp, _e6869);
                                                                    local_107 = _e6870.xyz;
                                                                }
                                                                let _e6873 = local_107;
                                                                em_1 = _e6873;
                                                                let _e6875 = colour_4;
                                                                let _e6876 = em_1;
                                                                let _e6877 = em_gain;
                                                                let _e6880 = frame;
                                                                let _e6885 = draw;
                                                                colour_4 = (_e6875 + (((_e6876 * _e6877) * (1.6f * _e6880.mat_water_shallow.w)) * _e6885.up.w));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e6894 = frame;
                                                let _e6901 = has_lm;
                                                let _e6902 = has_em;
                                                if (((!(kWorldDayOnly) && (kWorldPassMode != 2i)) && (_e6894.ground_color.w < -0.5f)) && (_e6901 || _e6902)) {
                                                    {
                                                        let _e6905 = draw;
                                                        ip = unpack2x16float(bitcast<u32>(_e6905.params.w));
                                                        let _e6911 = frame;
                                                        amb = _e6911.ambient_color.xyz;
                                                        let _e6915 = has_lm;
                                                        if _e6915 {
                                                            {
                                                                let _e6916 = flags;
                                                                if ((_e6916 & kFlagAoMap) != 0u) {
                                                                    let _e6920 = v_uv2_1;
                                                                    let _e6921 = textureSample(ao_map_tex, ao_map_smp, _e6920);
                                                                    local_108 = _e6921.y;
                                                                } else {
                                                                    local_108 = 1f;
                                                                }
                                                                let _e6925 = local_108;
                                                                ao_i = _e6925;
                                                                let _e6927 = t_1;
                                                                let _e6929 = ip;
                                                                let _e6932 = v_uv2_1;
                                                                let _e6933 = sample_light_map_clamp(_e6932);
                                                                let _e6935 = ao_i;
                                                                let _e6938 = amb;
                                                                colour_4 = ((_e6927.xyz * _e6929.x) * (_e6933.xyz + ((_e6935 + 0.05f) * _e6938)));
                                                                let _e6942 = has_em;
                                                                if _e6942 {
                                                                    let _e6943 = colour_4;
                                                                    let _e6944 = v_uv0_1;
                                                                    let _e6945 = draw;
                                                                    let _e6949 = textureSample(layer_c_tex, layer_c_smp, (_e6944 * _e6945.tint.xy));
                                                                    let _e6951 = ip;
                                                                    colour_4 = (_e6943 + (_e6949.xyz * _e6951.x));
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e6955 = t_1;
                                                                let _e6957 = ip;
                                                                let _e6960 = amb;
                                                                let _e6962 = v_uv0_1;
                                                                let _e6963 = draw;
                                                                let _e6967 = textureSample(light_map_tex, light_map_smp, (_e6962 * _e6963.tint.xy));
                                                                let _e6969 = ip;
                                                                colour_4 = (((_e6955.xyz * _e6957.x) * _e6960) + (_e6967.xyz * _e6969.x));
                                                            }
                                                        }
                                                        let _e6973 = colour_4;
                                                        let _e6974 = draw;
                                                        colour_4 = (_e6973 * _e6974.up.w);
                                                    }
                                                }
                                                let _e6978 = frame;
                                                let _e6983 = blend_2;
                                                let _e6986 = flags;
                                                let _e6992 = draw;
                                                if ((((_e6978.track_crowd_light.w > 0.5f) && (_e6983 == kOpaque)) && (_e6986 == 2049u)) && (abs((_e6992.params.w - 1f)) < 0.001f)) {
                                                    {
                                                        let _e7003 = n_16;
                                                        let _e7004 = up_10;
                                                        crowd_u = clamp((0.5f + (0.5f * dot(_e7003, _e7004))), 0f, 1f);
                                                        let _e7012 = frame;
                                                        c_dark = clamp(_e7012.track_crowd_dark.xyz, vec3(0.2f), vec3(1.5f));
                                                        let _e7021 = frame;
                                                        c_light = clamp(_e7021.track_crowd_light.xyz, vec3(0.5f), vec3(2f));
                                                        let _e7038 = crowd_u;
                                                        c_def = mix(vec3<f32>(0.501f, 0.521f, 0.541f), vec3<f32>(1.5f, 1.5f, 1.5f), vec3(_e7038));
                                                        let _e7042 = colour_4;
                                                        let _e7043 = c_dark;
                                                        let _e7044 = c_light;
                                                        let _e7045 = crowd_u;
                                                        let _e7048 = c_def;
                                                        colour_4 = (_e7042 * clamp((mix(_e7043, _e7044, vec3(_e7045)) / max(_e7048, vec3(0.1f))), vec3(0.55f), vec3(1.55f)));
                                                    }
                                                }
                                                let _e7059 = colour_4;
                                                let _e7060 = eye_dist;
                                                let _e7061 = view;
                                                let _e7063 = up_10;
                                                let _e7064 = sun_8;
                                                let _e7065 = apply_haze_dir(_e7059, _e7060, -(_e7061), _e7063, _e7064);
                                                colour_4 = _e7065;
                                                let _e7072 = blend_2;
                                                if ((kWorldPassMode == 2i) || ((kWorldPassMode == 3i) && (_e7072 == kCoverage))) {
                                                    {
                                                        let _e7076 = a2c_alpha;
                                                        alpha = _e7076;
                                                    }
                                                } else {
                                                    let _e7082 = blend_2;
                                                    if (((kWorldPassMode == 3i) || (kWorldPassMode == 5i)) && (_e7082 == kAlpha)) {
                                                        {
                                                            let _e7085 = flags;
                                                            let _e7089 = flags;
                                                            if (((_e7085 & kFlagVertexFade) != 0u) && ((_e7089 & kFlagDecalNoise) != 0u)) {
                                                                {
                                                                    let _e7094 = draw;
                                                                    c4_ = unpack2x16float(bitcast<u32>(_e7094.params.w));
                                                                    let _e7100 = v_uv0_1;
                                                                    let _e7101 = draw;
                                                                    let _e7105 = textureSample(splat_map_tex, splat_map_smp, (_e7100 * _e7101.tint.zw));
                                                                    mask_s = _e7105;
                                                                    let _e7107 = c4_;
                                                                    if (_e7107.y < 0f) {
                                                                        {
                                                                            let _e7111 = mask_s;
                                                                            if (_e7111.w < 0.99f) {
                                                                                let _e7115 = mask_s;
                                                                                local_109 = _e7115.w;
                                                                            } else {
                                                                                let _e7117 = mask_s;
                                                                                local_109 = dot(_e7117.xyz, vec3(0.3333f));
                                                                            }
                                                                            let _e7123 = local_109;
                                                                            mask_val = _e7123;
                                                                            let _e7125 = t_1;
                                                                            let _e7127 = mask_val;
                                                                            let _e7131 = v_colour_1;
                                                                            alpha = ((_e7125.w * _e7127) * smoothstep(0.02f, 0.98f, clamp(_e7131.w, 0f, 1f)));
                                                                        }
                                                                    } else {
                                                                        {
                                                                            let _e7138 = mask_s;
                                                                            if (_e7138.w < 0.99f) {
                                                                                let _e7142 = mask_s;
                                                                                local_110 = _e7142.w;
                                                                            } else {
                                                                                let _e7144 = mask_s;
                                                                                local_110 = dot(_e7144.xyz, vec3(0.3333f));
                                                                            }
                                                                            let _e7150 = local_110;
                                                                            noise_v = _e7150;
                                                                            let _e7152 = c4_;
                                                                            gain = min(abs(_e7152.x), 3.5f);
                                                                            let _e7158 = c4_;
                                                                            namp = min(abs(_e7158.y), 2.5f);
                                                                            let _e7165 = gain;
                                                                            let _e7166 = v_colour_1;
                                                                            let _e7172 = namp;
                                                                            let _e7173 = noise_v;
                                                                            fade = clamp(((0.5f + (_e7165 * (_e7166.w - 0.5f))) - (_e7172 * (_e7173 - 0.5f))), 0f, 1f);
                                                                            let _e7182 = t_1;
                                                                            let _e7184 = fade;
                                                                            alpha = (_e7182.w * _e7184);
                                                                        }
                                                                    }
                                                                }
                                                            } else {
                                                                let _e7186 = flags;
                                                                if ((_e7186 & kFlagRoad) != 0u) {
                                                                    {
                                                                        let _e7191 = v_colour_1;
                                                                        let _e7200 = eye_dist;
                                                                        alpha = ((1f - clamp(_e7191.z, 0f, 1f)) * (1f - smoothstep(100f, 200f, f32(_e7200))));
                                                                    }
                                                                } else {
                                                                    let _e7205 = flags;
                                                                    if ((_e7205 & kFlagVertexLit) != 0u) {
                                                                        {
                                                                            let _e7209 = t_1;
                                                                            alpha = clamp(_e7209.w, 0f, 1f);
                                                                        }
                                                                    } else {
                                                                        {
                                                                            let _e7214 = t_1;
                                                                            let _e7216 = flags;
                                                                            if ((_e7216 & kFlagVertexFade) != 0u) {
                                                                                let _e7220 = v_colour_1;
                                                                                local_111 = _e7220.x;
                                                                            } else {
                                                                                let _e7222 = v_colour_1;
                                                                                local_111 = _e7222.w;
                                                                            }
                                                                            let _e7225 = local_111;
                                                                            alpha = (_e7214.w * _e7225);
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e7227 = colour_4;
                                                let _e7228 = out_rgb(_e7227);
                                                encoded_2 = _e7228;
                                                let _e7230 = blend_2;
                                                if (_e7230 == kAlpha) {
                                                    {
                                                        let _e7232 = encoded_2;
                                                        let _e7233 = alpha;
                                                        let _e7234 = (_e7232 * _e7233);
                                                        let _e7235 = alpha;
                                                        out_color = vec4<f32>(_e7234.x, _e7234.y, _e7234.z, _e7235);
                                                        return;
                                                    }
                                                } else {
                                                    let _e7240 = blend_2;
                                                    if ((_e7240 == kOpaque) && kLinearOut) {
                                                        {
                                                            let _e7243 = encoded_2;
                                                            let _e7244 = surf_gloss;
                                                            out_color = vec4<f32>(_e7243.x, _e7243.y, _e7243.z, _e7244);
                                                            return;
                                                        }
                                                    } else {
                                                        {
                                                            let _e7249 = encoded_2;
                                                            let _e7250 = alpha;
                                                            out_color = vec4<f32>(_e7249.x, _e7249.y, _e7249.z, _e7250);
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
