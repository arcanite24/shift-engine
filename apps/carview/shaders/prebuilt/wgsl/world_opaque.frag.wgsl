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

fn hex_hash22_(p_12: vec2<f32>) -> vec2<f32> {
    var p_13: vec2<f32>;
    var p3_: vec3<f32>;

    p_13 = p_12;
    let _e221 = p_13;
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
    var up_10: vec3<f32>;
    var sun_8: vec3<f32>;
    var to_eye: vec3<f32>;
    var eye_dist: f32;
    var view: vec3<f32>;
    var n_geom: vec3<f32>;
    var fn_: vec3<f32>;
    var local_23: vec3<f32>;
    var local_24: vec3<f32>;
    var sun_col: vec3<f32>;
    var local_25: vec3<f32>;
    var sky_col: vec3<f32>;
    var local_26: vec3<f32>;
    var gnd_col: vec3<f32>;
    var local_27: f32;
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
    var local_28: f32;
    var rn_spec: f32;
    var r_mod: vec3<f32>;
    var vc: vec3<f32>;
    var local_29: vec3<f32>;
    var vc_1: vec3<f32>;
    var local_30: vec3<f32>;
    var n_14: vec3<f32>;
    var spec_slot_is_norm_b: bool = false;
    var explicit_norm_b: bool;
    var sp_avg: vec4<f32>;
    var local_31: f32;
    var local_32: f32;
    var local_33: f32;
    var nm_near: f32;
    var local_34: f32;
    var local_35: f32;
    var local_36: f32;
    var nm_far: f32;
    var fade_nm: f32;
    var hex_global_nm: bool;
    var nm_uv: vec2<f32>;
    var local_37: vec3<f32>;
    var nm_dp1_: vec3<f32>;
    var local_38: vec3<f32>;
    var nm_dp2_: vec3<f32>;
    var local_39: vec2<f32>;
    var nm_dx: vec2<f32>;
    var local_40: vec2<f32>;
    var nm_dy: vec2<f32>;
    var nm_dxy: vec2<f32>;
    var _n1_: vec2<f32>;
    var _n2_: vec2<f32>;
    var _n3_: vec2<f32>;
    var local_41: vec2<f32>;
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
    var local_42: vec3<f32>;
    var n_h0_: vec3<f32>;
    var n_h1_: vec3<f32>;
    var n_m: vec3<f32>;
    var n_l2_: f32;
    var local_43: vec3<f32>;
    var spec_mask: f32 = 1f;
    var has_real_spec: bool;
    var sp_uv: vec2<f32>;
    var sp_dx: vec2<f32>;
    var sp_dy: vec2<f32>;
    var sp_sample: vec4<f32>;
    var _s1_: vec4<f32>;
    var _s2_: vec4<f32>;
    var _s3_: vec4<f32>;
    var local_44: vec4<f32>;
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
    var local_45: f32;
    var sh_dist_lim: f32;
    var local_46: vec3<f32>;
    var sh_pos: vec3<f32>;
    var local_47: vec3<f32>;
    var s_val: f32;
    var local_48: f32;
    var local_49: f32;
    var shade: f32;
    var local_50: f32;
    var ibl_amb: f32;
    var is_prop_pix: bool;
    var is_veg_pix: bool;
    var local_51: f32;
    var day_bounce: f32;
    var local_52: f32;
    var local_53: f32;
    var amb_day_gain: f32;
    var local_54: vec3<f32>;
    var hemi_amb: vec3<f32>;
    var emissive_force: f32;
    var has_lm: bool;
    var has_em: bool;
    var lm_irrad: vec3<f32> = vec3(0f);
    var lm_gain: f32;
    var is_terrain_or_road: bool;
    var local_55: f32;
    var vcol_a_dark: f32;
    var albedo_shaded: vec3<f32>;
    var local_56: vec3<f32>;
    var sh_amb_mod: vec3<f32>;
    var local_57: f32;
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
    var local_58: f32;
    var dirt_road: f32;
    var road_asphalt_w: f32;
    var road_day: f32;
    var nv_road: f32;
    var road_refl_dir: vec3<f32>;
    var rs_dot: f32;
    var rs2_: f32;
    var local_59: f32;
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
    var local_60: vec3<f32>;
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
    var local_61: f32;
    var road_spec_scale: f32;
    var local_62: f32;
    var road_gloss: f32;
    var rp: vec2<f32>;
    var local_63: f32;
    var aa_gloss_cap: f32;
    var eff_gloss: f32;
    var local_64: f32;
    var fres_r: f32;
    var nh_r: f32;
    var nh_r2_: f32;
    var road_sun_vis: f32;
    var local_65: f32;
    var broad_spec: f32;
    var spec_r: f32;
    var local_66: f32;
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
    var local_67: i32;
    var local_68: i32;
    var hl_cap: i32;
    var hl_count: i32;
    var hl_night: f32;
    var local_69: f32;
    var hl_max_dist: f32;
    var local_70: f32;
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
    var local_71: f32;
    var att: f32;
    var edge: f32;
    var nl_hl: f32;
    var facing: f32;
    var local_72: vec3<f32>;
    var hl_road_spec: vec3<f32>;
    var local_73: i32;
    var dyn_cap: i32;
    var dyn_count: i32;
    var dyn_diff: vec3<f32> = vec3(0f);
    var dyn_spec: vec3<f32> = vec3(0f);
    var local_74: f32;
    var w_spec_pow: f32;
    var local_75: f32;
    var local_76: f32;
    var local_77: f32;
    var w_spec_gain: f32;
    var local_78: f32;
    var day_sun_w: f32;
    var i_5: i32 = 0i;
    var lpos: vec3<f32>;
    var radius: f32;
    var to_l: vec3<f32>;
    var d2_1: f32;
    var r2_: f32;
    var dist_1: f32;
    var L: vec3<f32>;
    var ndl_l: f32;
    var ratio: f32;
    var win: f32;
    var att_1: f32;
    var raw_lc: vec3<f32>;
    var is_red_brake: bool;
    var local_79: f32;
    var dyn_day_atten: f32;
    var lcol: vec3<f32>;
    var H_l: vec3<f32>;
    var nh_l: f32;
    var spec_s: f32;
    var lit_flag: f32;
    var em_gain: f32;
    var em_uv: vec2<f32>;
    var local_80: vec3<f32>;
    var em: vec3<f32>;
    var ip: vec2<f32>;
    var amb: vec3<f32>;
    var local_81: f32;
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
    let _e276 = draw;
    up_10 = normalize(_e276.up.xyz);
    let _e281 = draw;
    sun_8 = normalize(_e281.sun.xyz);
    let _e286 = frame;
    let _e289 = v_position_1;
    to_eye = (_e286.eye.xyz - _e289);
    let _e292 = to_eye;
    eye_dist = length(_e292);
    let _e295 = to_eye;
    let _e296 = eye_dist;
    view = vec3<f32>((_e295 / vec3(max(_e296, 0.0001f))));
    let _e304 = v_normal_1;
    let _e305 = v_normal_1;
    if (dot(_e304, _e305) > 0.00000001f) {
        {
            let _e309 = v_normal_1;
            n_geom = normalize(_e309);
        }
    } else {
        {
            let _e311 = dp1_quad;
            let _e312 = dp2_quad;
            fn_ = cross(_e311, _e312);
            let _e315 = fn_;
            let _e316 = fn_;
            if (dot(_e315, _e316) > 0.0000000001f) {
                let _e320 = fn_;
                local_23 = vec3<f32>(normalize(_e320));
            } else {
                let _e323 = up_10;
                local_23 = _e323;
            }
            let _e325 = local_23;
            n_geom = _e325;
        }
    }
    let _e326 = blend_1;
    let _e328 = flags;
    let _e333 = flags;
    let _e338 = n_geom;
    let _e339 = view;
    if ((((_e326 == kCoverage) || ((_e328 & kFlagAnimFlag) != 0u)) && ((_e333 & kFlagBillboard) == 0u)) && (dot(_e338, _e339) < 0f)) {
        {
            let _e344 = n_geom;
            n_geom = -(_e344);
        }
    }
    let _e346 = frame;
    if (_e346.sun_color.w >= 0f) {
        let _e351 = frame;
        local_24 = _e351.sun_color.xyz;
    } else {
        local_24 = kSunColour;
    }
    let _e355 = local_24;
    sun_col = _e355;
    let _e357 = frame;
    if (_e357.sun_color.w >= 0f) {
        let _e362 = frame;
        local_25 = _e362.sky_color.xyz;
    } else {
        local_25 = kSkyColour;
    }
    let _e366 = local_25;
    sky_col = _e366;
    let _e368 = frame;
    if (_e368.sun_color.w >= 0f) {
        let _e373 = frame;
        local_26 = _e373.ground_color.xyz;
    } else {
        local_26 = kGroundColour;
    }
    let _e377 = local_26;
    gnd_col = _e377;
    let _e379 = frame;
    if (_e379.track_light_color.w > 0.5f) {
        let _e384 = sun_col;
        let _e385 = frame;
        sun_col = (_e384 * _e385.track_light_color.xyz);
    }
    let _e389 = frame;
    if (_e389.track_dark_color.w > 0.001f) {
        {
            let _e394 = gnd_col;
            let _e395 = frame;
            let _e398 = frame;
            gnd_col = mix(_e394, _e395.track_dark_color.xyz, vec3(clamp(_e398.track_dark_color.w, 0f, 1f)));
        }
    }
    let _e406 = frame;
    if (_e406.sun_color.w >= 0f) {
        let _e411 = frame;
        local_27 = clamp(_e411.sun_color.w, 0f, 1f);
    } else {
        let _e417 = frame;
        local_27 = clamp(_e417.shadow.z, 0f, 1f);
    }
    let _e424 = local_27;
    shadow_scale = _e424;
    let _e443 = v_uv0_1;
    let _e444 = draw;
    uv_b_saved = (_e443 * _e444.tint.zw);
    let _e460 = flags;
    if ((_e460 & kFlagTextured) != 0u) {
        {
            let _e471 = frame;
            hex_global = ((((kEnableHexTiling && (kWorldPassMode != 2i)) && !(kEnvProbe)) && !(kMobileFast)) && (_e471.shadow_bias.z > 0.5f));
            let _e478 = hex_global;
            let _e479 = flags;
            let _e487 = flags;
            if ((_e478 && ((_e479 & 12u) != 0u)) && ((_e487 & 1048608u) == 0u)) {
                {
                    let _e497 = n_geom;
                    let _e498 = up_10;
                    ny_w = smoothstep(0.72f, 0.84f, abs(dot(_e497, _e498)));
                    let _e506 = eye_dist;
                    dist_w = (1f - smoothstep(180f, 220f, f32(_e506)));
                    let _e511 = ny_w;
                    let _e512 = dist_w;
                    hex_blend = (_e511 * _e512);
                }
            }
            let _e514 = hex_blend;
            use_hex = (_e514 > 0.001f);
            let _e517 = v_uv0_1;
            let _e518 = draw;
            uv_a = (_e517 * _e518.tint.xy);
            let _e523 = hex_global;
            if _e523 {
                {
                    let _e524 = uv0_dx_quad;
                    let _e525 = draw;
                    uv_a_dx = (_e524 * _e525.tint.xy);
                    let _e530 = uv0_dy_quad;
                    let _e531 = draw;
                    uv_a_dy = (_e530 * _e531.tint.xy);
                    let _e536 = use_hex;
                    if _e536 {
                        {
                            loop {
                                {
                                    let _e538 = uv_a;
                                    let _e541 = hex_tile_setup(_e538, (&_bw));
                                    hex_a = _e541;
                                    let _e542 = hex_a;
                                    let _e544 = hex_a;
                                    let _e546 = uv_a_dx;
                                    let _e547 = hex_rot_v(_e544.cs1_, _e546);
                                    let _e548 = hex_a;
                                    let _e550 = uv_a_dy;
                                    let _e551 = hex_rot_v(_e548.cs1_, _e550);
                                    let _e552 = textureSampleGrad(albedo_tex, albedo_smp, _e542.uv1_, _e547, _e551);
                                    _c1_ = _e552;
                                    let _e554 = hex_a;
                                    let _e556 = hex_a;
                                    let _e558 = uv_a_dx;
                                    let _e559 = hex_rot_v(_e556.cs2_, _e558);
                                    let _e560 = hex_a;
                                    let _e562 = uv_a_dy;
                                    let _e563 = hex_rot_v(_e560.cs2_, _e562);
                                    let _e564 = textureSampleGrad(albedo_tex, albedo_smp, _e554.uv2_, _e559, _e563);
                                    _c2_ = _e564;
                                    let _e566 = hex_a;
                                    let _e568 = hex_a;
                                    let _e570 = uv_a_dx;
                                    let _e571 = hex_rot_v(_e568.cs3_, _e570);
                                    let _e572 = hex_a;
                                    let _e574 = uv_a_dy;
                                    let _e575 = hex_rot_v(_e572.cs3_, _e574);
                                    let _e576 = textureSampleGrad(albedo_tex, albedo_smp, _e566.uv3_, _e571, _e575);
                                    _c3_ = _e576;
                                    let _e578 = _c1_;
                                    let _e579 = _c2_;
                                    let _e580 = _c3_;
                                    let _e581 = _bw;
                                    let _e582 = hex_tile_weights(_e578, _e579, _e580, _e581);
                                    hex_w_a = _e582;
                                    let _e583 = _c1_;
                                    let _e584 = hex_w_a;
                                    let _e587 = _c2_;
                                    let _e588 = hex_w_a;
                                    let _e592 = _c3_;
                                    let _e593 = hex_w_a;
                                    t_1 = (((_e583 * _e584.x) + (_e587 * _e588.y)) + (_e592 * _e593.z));
                                }
                                if true {
                                    break;
                                }
                            }
                            let _e599 = hex_blend;
                            if (_e599 < 0.999f) {
                                {
                                    let _e602 = uv_a;
                                    let _e603 = uv_a_dx;
                                    let _e604 = uv_a_dy;
                                    let _e605 = textureSampleGrad(albedo_tex, albedo_smp, _e602, _e603, _e604);
                                    let _e606 = t_1;
                                    let _e607 = hex_blend;
                                    t_1 = mix(_e605, _e606, vec4(_e607));
                                }
                            }
                        }
                    } else {
                        {
                            let _e610 = uv_a;
                            let _e611 = uv_a_dx;
                            let _e612 = uv_a_dy;
                            let _e613 = textureSampleGrad(albedo_tex, albedo_smp, _e610, _e611, _e612);
                            t_1 = _e613;
                        }
                    }
                }
            } else {
                {
                    let _e614 = uv_a;
                    let _e615 = textureSample(albedo_tex, albedo_smp, _e614);
                    t_1 = _e615;
                }
            }
            let _e618 = flags;
            if ((kWorldPassMode != 2i) && ((_e618 & 12u) != 0u)) {
                {
                    let _e626 = v_uv0_1;
                    let _e627 = draw;
                    uv_b = (_e626 * _e627.tint.zw);
                    let _e632 = uv_b;
                    uv_b_saved = _e632;
                    let _e634 = hex_global;
                    if _e634 {
                        {
                            let _e635 = uv0_dx_quad;
                            let _e636 = draw;
                            uv_b_dx = (_e635 * _e636.tint.zw);
                            let _e641 = uv0_dy_quad;
                            let _e642 = draw;
                            uv_b_dy = (_e641 * _e642.tint.zw);
                            let _e647 = use_hex;
                            if _e647 {
                                {
                                    loop {
                                        {
                                            let _e649 = uv_b;
                                            let _e652 = hex_tile_setup(_e649, (&_bw_1));
                                            hex_b = _e652;
                                            let _e653 = hex_b;
                                            let _e655 = hex_b;
                                            let _e657 = uv_b_dx;
                                            let _e658 = hex_rot_v(_e655.cs1_, _e657);
                                            let _e659 = hex_b;
                                            let _e661 = uv_b_dy;
                                            let _e662 = hex_rot_v(_e659.cs1_, _e661);
                                            let _e663 = textureSampleGrad(layer_b_tex, layer_b_smp, _e653.uv1_, _e658, _e662);
                                            _c1_1 = _e663;
                                            let _e665 = hex_b;
                                            let _e667 = hex_b;
                                            let _e669 = uv_b_dx;
                                            let _e670 = hex_rot_v(_e667.cs2_, _e669);
                                            let _e671 = hex_b;
                                            let _e673 = uv_b_dy;
                                            let _e674 = hex_rot_v(_e671.cs2_, _e673);
                                            let _e675 = textureSampleGrad(layer_b_tex, layer_b_smp, _e665.uv2_, _e670, _e674);
                                            _c2_1 = _e675;
                                            let _e677 = hex_b;
                                            let _e679 = hex_b;
                                            let _e681 = uv_b_dx;
                                            let _e682 = hex_rot_v(_e679.cs3_, _e681);
                                            let _e683 = hex_b;
                                            let _e685 = uv_b_dy;
                                            let _e686 = hex_rot_v(_e683.cs3_, _e685);
                                            let _e687 = textureSampleGrad(layer_b_tex, layer_b_smp, _e677.uv3_, _e682, _e686);
                                            _c3_1 = _e687;
                                            let _e689 = _c1_1;
                                            let _e690 = _c2_1;
                                            let _e691 = _c3_1;
                                            let _e692 = _bw_1;
                                            let _e693 = hex_tile_weights(_e689, _e690, _e691, _e692);
                                            hex_w_b = _e693;
                                            let _e694 = _c1_1;
                                            let _e695 = hex_w_b;
                                            let _e698 = _c2_1;
                                            let _e699 = hex_w_b;
                                            let _e703 = _c3_1;
                                            let _e704 = hex_w_b;
                                            b_2 = (((_e694 * _e695.x) + (_e698 * _e699.y)) + (_e703 * _e704.z));
                                        }
                                        if true {
                                            break;
                                        }
                                    }
                                    let _e710 = hex_blend;
                                    if (_e710 < 0.999f) {
                                        {
                                            let _e713 = uv_b;
                                            let _e714 = uv_b_dx;
                                            let _e715 = uv_b_dy;
                                            let _e716 = textureSampleGrad(layer_b_tex, layer_b_smp, _e713, _e714, _e715);
                                            let _e717 = b_2;
                                            let _e718 = hex_blend;
                                            b_2 = mix(_e716, _e717, vec4(_e718));
                                        }
                                    }
                                }
                            } else {
                                {
                                    let _e721 = uv_b;
                                    let _e722 = uv_b_dx;
                                    let _e723 = uv_b_dy;
                                    let _e724 = textureSampleGrad(layer_b_tex, layer_b_smp, _e721, _e722, _e723);
                                    b_2 = _e724;
                                }
                            }
                        }
                    } else {
                        {
                            let _e725 = uv_b;
                            let _e726 = textureSample(layer_b_tex, layer_b_smp, _e725);
                            b_2 = _e726;
                        }
                    }
                    let _e727 = flags;
                    if ((_e727 & kFlagSplat) != 0u) {
                        {
                            let _e731 = v_uv1_1;
                            let _e732 = textureSample(splat_map_tex, splat_map_smp, _e731);
                            sp = _e732;
                            let _e734 = sp;
                            layer_b_w = clamp(_e734.x, 0f, 1f);
                            let _e739 = t_1;
                            let _e740 = b_2;
                            let _e741 = layer_b_w;
                            t_1 = mix(_e739, _e740, vec4(_e741));
                            let _e744 = flags;
                            if ((_e744 & kFlagLayerC) != 0u) {
                                {
                                    let _e748 = draw;
                                    tc = unpack2x16float(bitcast<u32>(_e748.params.w));
                                    let _e754 = tc;
                                    if (abs(_e754.x) < 0.0001f) {
                                        let _e760 = draw;
                                        tc.x = _e760.tint.z;
                                    }
                                    let _e763 = tc;
                                    if (abs(_e763.y) < 0.0001f) {
                                        let _e769 = draw;
                                        tc.y = _e769.tint.w;
                                    }
                                    let _e772 = v_uv0_1;
                                    let _e773 = tc;
                                    uv_c = (_e772 * _e773);
                                    let _e777 = hex_global;
                                    if _e777 {
                                        {
                                            let _e778 = uv0_dx_quad;
                                            let _e779 = tc;
                                            uv_c_dx = (_e778 * _e779);
                                            let _e782 = uv0_dy_quad;
                                            let _e783 = tc;
                                            uv_c_dy = (_e782 * _e783);
                                            let _e786 = use_hex;
                                            if _e786 {
                                                {
                                                    loop {
                                                        {
                                                            loop {
                                                                {
                                                                    let _e790 = uv_c;
                                                                    let _e793 = hex_tile_setup(_e790, (&_bw_2));
                                                                    _hs = _e793;
                                                                    let _e794 = _hs;
                                                                    let _e796 = _hs;
                                                                    let _e798 = uv_c_dx;
                                                                    let _e799 = hex_rot_v(_e796.cs1_, _e798);
                                                                    let _e800 = _hs;
                                                                    let _e802 = uv_c_dy;
                                                                    let _e803 = hex_rot_v(_e800.cs1_, _e802);
                                                                    let _e804 = textureSampleGrad(layer_c_tex, layer_c_smp, _e794.uv1_, _e799, _e803);
                                                                    _c1_2 = _e804;
                                                                    let _e806 = _hs;
                                                                    let _e808 = _hs;
                                                                    let _e810 = uv_c_dx;
                                                                    let _e811 = hex_rot_v(_e808.cs2_, _e810);
                                                                    let _e812 = _hs;
                                                                    let _e814 = uv_c_dy;
                                                                    let _e815 = hex_rot_v(_e812.cs2_, _e814);
                                                                    let _e816 = textureSampleGrad(layer_c_tex, layer_c_smp, _e806.uv2_, _e811, _e815);
                                                                    _c2_2 = _e816;
                                                                    let _e818 = _hs;
                                                                    let _e820 = _hs;
                                                                    let _e822 = uv_c_dx;
                                                                    let _e823 = hex_rot_v(_e820.cs3_, _e822);
                                                                    let _e824 = _hs;
                                                                    let _e826 = uv_c_dy;
                                                                    let _e827 = hex_rot_v(_e824.cs3_, _e826);
                                                                    let _e828 = textureSampleGrad(layer_c_tex, layer_c_smp, _e818.uv3_, _e823, _e827);
                                                                    _c3_2 = _e828;
                                                                    let _e830 = _c1_2;
                                                                    let _e831 = _c2_2;
                                                                    let _e832 = _c3_2;
                                                                    let _e833 = _bw_2;
                                                                    let _e834 = hex_tile_weights(_e830, _e831, _e832, _e833);
                                                                    _hw = _e834;
                                                                    let _e835 = _c1_2;
                                                                    let _e836 = _hw;
                                                                    let _e839 = _c2_2;
                                                                    let _e840 = _hw;
                                                                    let _e844 = _c3_2;
                                                                    let _e845 = _hw;
                                                                    c_11 = (((_e835 * _e836.x) + (_e839 * _e840.y)) + (_e844 * _e845.z));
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
                                                    let _e853 = hex_blend;
                                                    if (_e853 < 0.999f) {
                                                        {
                                                            let _e856 = uv_c;
                                                            let _e857 = uv_c_dx;
                                                            let _e858 = uv_c_dy;
                                                            let _e859 = textureSampleGrad(layer_c_tex, layer_c_smp, _e856, _e857, _e858);
                                                            let _e860 = c_11;
                                                            let _e861 = hex_blend;
                                                            c_11 = mix(_e859, _e860, vec4(_e861));
                                                        }
                                                    }
                                                }
                                            } else {
                                                {
                                                    let _e864 = uv_c;
                                                    let _e865 = uv_c_dx;
                                                    let _e866 = uv_c_dy;
                                                    let _e867 = textureSampleGrad(layer_c_tex, layer_c_smp, _e864, _e865, _e866);
                                                    c_11 = _e867;
                                                }
                                            }
                                        }
                                    } else {
                                        {
                                            let _e868 = uv_c;
                                            let _e869 = textureSample(layer_c_tex, layer_c_smp, _e868);
                                            c_11 = _e869;
                                        }
                                    }
                                    let _e870 = sp;
                                    let _e872 = c_11;
                                    wc = clamp((_e870.y * _e872.w), 0f, 1f);
                                    let _e879 = wc;
                                    layer_c_w = _e879;
                                    let _e880 = t_1;
                                    let _e881 = c_11;
                                    let _e882 = wc;
                                    t_1 = mix(_e880, _e881, vec4(_e882));
                                }
                            }
                        }
                    } else {
                        {
                            let _e889 = eye_dist;
                            let _e894 = flags;
                            let _e899 = flags;
                            if (((!(kEnvProbe) && (!(kMobileFast) || (_e889 < 50f))) && ((_e894 & kFlagRoad) != 0u)) && ((_e899 & kFlagRoadNoise) != 0u)) {
                                {
                                    let _e904 = v_uv0_1;
                                    let _e907 = textureSample(splat_map_tex, splat_map_smp, (_e904 * 0.5f));
                                    road_noise_luma = dot(_e907.xyz, vec3<f32>(0.299f, 0.587f, 0.114f));
                                    let _e914 = road_noise_luma;
                                    noise_edge = ((_e914 - 0.5f) * 0.3f);
                                }
                            }
                            let _e919 = v_colour_1;
                            raw_b = clamp(_e919.x, 0f, 1f);
                            let _e927 = raw_b;
                            let _e932 = raw_b;
                            edge_mask_b = (smoothstep(0f, 0.12f, _e927) * (1f - smoothstep(0.88f, 1f, _e932)));
                            let _e937 = raw_b;
                            let _e938 = noise_edge;
                            let _e939 = edge_mask_b;
                            layer_b_w = clamp((_e937 + (_e938 * _e939)), 0f, 1f);
                            let _e945 = t_1;
                            let _e946 = b_2;
                            let _e947 = layer_b_w;
                            t_1 = mix(_e945, _e946, vec4(_e947));
                            let _e950 = flags;
                            if ((_e950 & kFlagLayerC) != 0u) {
                                {
                                    let _e954 = draw;
                                    tc_1 = unpack2x16float(bitcast<u32>(_e954.params.w));
                                    let _e960 = tc_1;
                                    if (abs(_e960.x) < 0.0001f) {
                                        let _e966 = draw;
                                        tc_1.x = _e966.tint.z;
                                    }
                                    let _e969 = tc_1;
                                    if (abs(_e969.y) < 0.0001f) {
                                        let _e975 = draw;
                                        tc_1.y = _e975.tint.w;
                                    }
                                    let _e978 = v_uv0_1;
                                    let _e979 = tc_1;
                                    uv_c_1 = (_e978 * _e979);
                                    let _e983 = hex_global;
                                    if _e983 {
                                        {
                                            let _e984 = uv0_dx_quad;
                                            let _e985 = tc_1;
                                            uv_c_dx_1 = (_e984 * _e985);
                                            let _e988 = uv0_dy_quad;
                                            let _e989 = tc_1;
                                            uv_c_dy_1 = (_e988 * _e989);
                                            let _e992 = use_hex;
                                            if _e992 {
                                                {
                                                    loop {
                                                        {
                                                            loop {
                                                                {
                                                                    let _e996 = uv_c_1;
                                                                    let _e999 = hex_tile_setup(_e996, (&_bw_3));
                                                                    _hs_1 = _e999;
                                                                    let _e1000 = _hs_1;
                                                                    let _e1002 = _hs_1;
                                                                    let _e1004 = uv_c_dx_1;
                                                                    let _e1005 = hex_rot_v(_e1002.cs1_, _e1004);
                                                                    let _e1006 = _hs_1;
                                                                    let _e1008 = uv_c_dy_1;
                                                                    let _e1009 = hex_rot_v(_e1006.cs1_, _e1008);
                                                                    let _e1010 = textureSampleGrad(layer_c_tex, layer_c_smp, _e1000.uv1_, _e1005, _e1009);
                                                                    _c1_3 = _e1010;
                                                                    let _e1012 = _hs_1;
                                                                    let _e1014 = _hs_1;
                                                                    let _e1016 = uv_c_dx_1;
                                                                    let _e1017 = hex_rot_v(_e1014.cs2_, _e1016);
                                                                    let _e1018 = _hs_1;
                                                                    let _e1020 = uv_c_dy_1;
                                                                    let _e1021 = hex_rot_v(_e1018.cs2_, _e1020);
                                                                    let _e1022 = textureSampleGrad(layer_c_tex, layer_c_smp, _e1012.uv2_, _e1017, _e1021);
                                                                    _c2_3 = _e1022;
                                                                    let _e1024 = _hs_1;
                                                                    let _e1026 = _hs_1;
                                                                    let _e1028 = uv_c_dx_1;
                                                                    let _e1029 = hex_rot_v(_e1026.cs3_, _e1028);
                                                                    let _e1030 = _hs_1;
                                                                    let _e1032 = uv_c_dy_1;
                                                                    let _e1033 = hex_rot_v(_e1030.cs3_, _e1032);
                                                                    let _e1034 = textureSampleGrad(layer_c_tex, layer_c_smp, _e1024.uv3_, _e1029, _e1033);
                                                                    _c3_3 = _e1034;
                                                                    let _e1036 = _c1_3;
                                                                    let _e1037 = _c2_3;
                                                                    let _e1038 = _c3_3;
                                                                    let _e1039 = _bw_3;
                                                                    let _e1040 = hex_tile_weights(_e1036, _e1037, _e1038, _e1039);
                                                                    _hw_1 = _e1040;
                                                                    let _e1041 = _c1_3;
                                                                    let _e1042 = _hw_1;
                                                                    let _e1045 = _c2_3;
                                                                    let _e1046 = _hw_1;
                                                                    let _e1050 = _c3_3;
                                                                    let _e1051 = _hw_1;
                                                                    c_12 = (((_e1041 * _e1042.x) + (_e1045 * _e1046.y)) + (_e1050 * _e1051.z));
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
                                                    let _e1059 = hex_blend;
                                                    if (_e1059 < 0.999f) {
                                                        {
                                                            let _e1062 = uv_c_1;
                                                            let _e1063 = uv_c_dx_1;
                                                            let _e1064 = uv_c_dy_1;
                                                            let _e1065 = textureSampleGrad(layer_c_tex, layer_c_smp, _e1062, _e1063, _e1064);
                                                            let _e1066 = c_12;
                                                            let _e1067 = hex_blend;
                                                            c_12 = mix(_e1065, _e1066, vec4(_e1067));
                                                        }
                                                    }
                                                }
                                            } else {
                                                {
                                                    let _e1070 = uv_c_1;
                                                    let _e1071 = uv_c_dx_1;
                                                    let _e1072 = uv_c_dy_1;
                                                    let _e1073 = textureSampleGrad(layer_c_tex, layer_c_smp, _e1070, _e1071, _e1072);
                                                    c_12 = _e1073;
                                                }
                                            }
                                        }
                                    } else {
                                        {
                                            let _e1074 = uv_c_1;
                                            let _e1075 = textureSample(layer_c_tex, layer_c_smp, _e1074);
                                            c_12 = _e1075;
                                        }
                                    }
                                    let _e1076 = v_colour_1;
                                    raw_c = clamp(_e1076.y, 0f, 1f);
                                    let _e1084 = raw_c;
                                    let _e1089 = raw_c;
                                    edge_mask_c = (smoothstep(0f, 0.12f, _e1084) * (1f - smoothstep(0.88f, 1f, _e1089)));
                                    let _e1094 = raw_c;
                                    let _e1095 = noise_edge;
                                    let _e1096 = edge_mask_c;
                                    layer_c_w = clamp((_e1094 + (_e1095 * _e1096)), 0f, 1f);
                                    let _e1102 = t_1;
                                    let _e1103 = c_12;
                                    let _e1104 = layer_c_w;
                                    t_1 = mix(_e1102, _e1103, vec4(_e1104));
                                }
                            }
                        }
                    }
                }
            }
            let _e1111 = flags;
            if (((kWorldPassMode != 2i) && !(kEnvProbe)) && ((_e1111 & kFlagRoad) != 0u)) {
                {
                    let _e1116 = flags;
                    let _e1121 = eye_dist;
                    if (((_e1116 & kFlagRoadNoise) != 0u) && (!(kMobileFast) || (_e1121 < 50f))) {
                        {
                            let _e1126 = road_noise_luma;
                            if (_e1126 >= 0f) {
                                let _e1129 = road_noise_luma;
                                local_28 = _e1129;
                            } else {
                                let _e1130 = v_uv0_1;
                                let _e1133 = textureSample(splat_map_tex, splat_map_smp, (_e1130 * 0.5f));
                                local_28 = dot(_e1133.xyz, vec3<f32>(0.299f, 0.587f, 0.114f));
                            }
                            let _e1141 = local_28;
                            rn_spec = _e1141;
                            let _e1143 = road_spec_mod;
                            let _e1146 = rn_spec;
                            road_spec_mod = (_e1143 * mix(0.88f, 1.12f, _e1146));
                        }
                    }
                    let _e1149 = flags;
                    let _e1154 = eye_dist;
                    if (((_e1149 & kFlagRoadModulate) != 0u) && (!(kMobileFast) || (_e1154 < 85f))) {
                        {
                            let _e1159 = v_uv1_1;
                            let _e1160 = textureSample(spec_map_tex, spec_map_smp, _e1159);
                            r_mod = _e1160.xyz;
                            let _e1163 = t_1;
                            let _e1165 = t_1;
                            let _e1171 = r_mod;
                            let _e1178 = (_e1165.xyz * clamp(mix(vec3(0.82f), vec3(1.16f), _e1171), vec3(0.75f), vec3(1.22f)));
                            t_1.x = _e1178.x;
                            t_1.y = _e1178.y;
                            t_1.z = _e1178.z;
                            let _e1185 = road_spec_mod;
                            let _e1188 = r_mod;
                            road_spec_mod = (_e1185 * mix(0.86f, 1.14f, dot(_e1188, vec3(0.3333f))));
                        }
                    }
                }
            }
            let _e1194 = flags;
            if ((_e1194 & kFlagVertexLit) != 0u) {
                {
                    let _e1198 = v_colour_1;
                    vc = max(_e1198.xyz, vec3(0f));
                    let _e1204 = t_1;
                    let _e1206 = t_1;
                    if kMobileFast {
                        let _e1208 = vc;
                        let _e1209 = vc;
                        local_29 = (_e1208 * _e1209);
                    } else {
                        let _e1211 = vc;
                        local_29 = pow(_e1211, vec3(2.2f));
                    }
                    let _e1216 = local_29;
                    let _e1217 = (_e1206.xyz * _e1216);
                    t_1.x = _e1217.x;
                    t_1.y = _e1217.y;
                    t_1.z = _e1217.z;
                }
            }
        }
    } else {
        let _e1224 = flags;
        if ((_e1224 & kFlagVertexLit) != 0u) {
            {
                let _e1228 = v_colour_1;
                vc_1 = max(_e1228.xyz, vec3(0f));
                if kMobileFast {
                    let _e1234 = vc_1;
                    let _e1235 = vc_1;
                    local_30 = (_e1234 * _e1235);
                } else {
                    let _e1237 = vc_1;
                    local_30 = pow(_e1237, vec3(2.2f));
                }
                let _e1242 = local_30;
                let _e1243 = draw;
                let _e1246 = (_e1242 * _e1243.tint.xyz);
                let _e1247 = v_colour_1;
                t_1 = vec4<f32>(_e1246.x, _e1246.y, _e1246.z, _e1247.w);
            }
        } else {
            {
                let _e1253 = draw;
                let _e1255 = _e1253.tint.xyz;
                t_1 = vec4<f32>(_e1255.x, _e1255.y, _e1255.z, 1f);
            }
        }
    }
    let _e1261 = n_geom;
    n_14 = _e1261;
    let _e1268 = flags;
    let _e1273 = flags;
    let _e1278 = flags;
    let _e1286 = flags;
    if (((((!(kEnvProbe) && !(kMobileFast)) && ((_e1268 & kFlagNormalMap) != 0u)) && ((_e1273 & kFlagBillboard) == 0u)) && ((_e1278 & 12u) != 0u)) && ((_e1286 & kFlagRoadModulate) == 0u)) {
        {
            let _e1291 = flags;
            let _e1298 = flags;
            explicit_norm_b = (((_e1291 & 1081344u) == 0u) && ((_e1298 & kFlagWaterNormalB) != 0u));
            let _e1304 = explicit_norm_b;
            if _e1304 {
                {
                    spec_slot_is_norm_b = true;
                }
            } else {
                let _e1306 = flags;
                if ((_e1306 & kFlagSpecMap) != 0u) {
                    {
                        let _e1313 = textureSampleLevel(spec_map_tex, spec_map_smp, vec2(0.5f), 10f);
                        sp_avg = _e1313;
                        let _e1315 = sp_avg;
                        let _e1319 = sp_avg;
                        let _e1324 = sp_avg;
                        let _e1332 = sp_avg;
                        if ((((_e1315.z < 0.001f) && (_e1319.w > 0.995f)) && (abs((_e1324.x - 0.5f)) < 0.2f)) && (abs((_e1332.y - 0.5f)) < 0.2f)) {
                            {
                                spec_slot_is_norm_b = true;
                            }
                        }
                    }
                }
            }
        }
    }
    let _e1342 = flags;
    let _e1347 = flags;
    let _e1352 = draw;
    if (((!(kEnvProbe) && ((_e1342 & kFlagNormalMap) != 0u)) && ((_e1347 & kFlagBillboard) == 0u)) && (_e1352.params.z < 0.5f)) {
        {
            if kMobileFast {
                let _e1358 = flags;
                if ((_e1358 & kFlagRoad) != 0u) {
                    local_31 = 24f;
                } else {
                    local_31 = 22f;
                }
                let _e1365 = local_31;
                local_33 = _e1365;
            } else {
                let _e1366 = flags;
                if ((_e1366 & kFlagRoad) != 0u) {
                    local_32 = 95f;
                } else {
                    local_32 = 75f;
                }
                let _e1373 = local_32;
                local_33 = _e1373;
            }
            let _e1375 = local_33;
            nm_near = _e1375;
            if kMobileFast {
                let _e1377 = flags;
                if ((_e1377 & kFlagRoad) != 0u) {
                    local_34 = 44f;
                } else {
                    local_34 = 40f;
                }
                let _e1384 = local_34;
                local_36 = _e1384;
            } else {
                let _e1385 = flags;
                if ((_e1385 & kFlagRoad) != 0u) {
                    local_35 = 165f;
                } else {
                    local_35 = 130f;
                }
                let _e1392 = local_35;
                local_36 = _e1392;
            }
            let _e1394 = local_36;
            nm_far = _e1394;
            let _e1397 = nm_near;
            let _e1398 = nm_far;
            let _e1399 = eye_dist;
            fade_nm = (1f - smoothstep(_e1397, _e1398, _e1399));
            let _e1403 = fade_nm;
            if (_e1403 > 0.001f) {
                {
                    let _e1411 = frame;
                    hex_global_nm = (((kEnableHexTiling && (kWorldPassMode != 2i)) && !(kMobileFast)) && (_e1411.shadow_bias.z > 0.5f));
                    let _e1418 = v_uv0_1;
                    let _e1419 = draw;
                    nm_uv = (_e1418 * _e1419.tint.xy);
                    if kMobileFast {
                        let _e1424 = v_position_1;
                        let _e1425 = dpdx(_e1424);
                        local_37 = _e1425;
                    } else {
                        let _e1426 = dp1_quad;
                        local_37 = _e1426;
                    }
                    let _e1428 = local_37;
                    nm_dp1_ = _e1428;
                    if kMobileFast {
                        let _e1430 = v_position_1;
                        let _e1431 = dpdy(_e1430);
                        local_38 = _e1431;
                    } else {
                        let _e1432 = dp2_quad;
                        local_38 = _e1432;
                    }
                    let _e1434 = local_38;
                    nm_dp2_ = _e1434;
                    if kMobileFast {
                        let _e1436 = v_uv0_1;
                        let _e1437 = dpdx(_e1436);
                        local_39 = _e1437;
                    } else {
                        let _e1438 = uv0_dx_quad;
                        local_39 = _e1438;
                    }
                    let _e1440 = local_39;
                    let _e1441 = draw;
                    nm_dx = (_e1440 * _e1441.tint.xy);
                    if kMobileFast {
                        let _e1446 = v_uv0_1;
                        let _e1447 = dpdy(_e1446);
                        local_40 = _e1447;
                    } else {
                        let _e1448 = uv0_dy_quad;
                        local_40 = _e1448;
                    }
                    let _e1450 = local_40;
                    let _e1451 = draw;
                    nm_dy = (_e1450 * _e1451.tint.xy);
                    let _e1457 = hex_global_nm;
                    if _e1457 {
                        {
                            let _e1458 = use_hex;
                            if _e1458 {
                                {
                                    loop {
                                        {
                                            let _e1459 = hex_a;
                                            let _e1461 = hex_a;
                                            let _e1463 = hex_a;
                                            let _e1465 = nm_dx;
                                            let _e1466 = hex_rot_v(_e1463.cs1_, _e1465);
                                            let _e1467 = hex_a;
                                            let _e1469 = nm_dy;
                                            let _e1470 = hex_rot_v(_e1467.cs1_, _e1469);
                                            let _e1471 = textureSampleGrad(normal_map_tex, normal_map_smp, _e1461.uv1_, _e1466, _e1470);
                                            let _e1478 = hex_rot_t(_e1459.cs1_, ((_e1471.xy * 2f) - vec2(1f)));
                                            _n1_ = _e1478;
                                            let _e1480 = hex_a;
                                            let _e1482 = hex_a;
                                            let _e1484 = hex_a;
                                            let _e1486 = nm_dx;
                                            let _e1487 = hex_rot_v(_e1484.cs2_, _e1486);
                                            let _e1488 = hex_a;
                                            let _e1490 = nm_dy;
                                            let _e1491 = hex_rot_v(_e1488.cs2_, _e1490);
                                            let _e1492 = textureSampleGrad(normal_map_tex, normal_map_smp, _e1482.uv2_, _e1487, _e1491);
                                            let _e1499 = hex_rot_t(_e1480.cs2_, ((_e1492.xy * 2f) - vec2(1f)));
                                            _n2_ = _e1499;
                                            let _e1501 = hex_a;
                                            let _e1503 = hex_a;
                                            let _e1505 = hex_a;
                                            let _e1507 = nm_dx;
                                            let _e1508 = hex_rot_v(_e1505.cs3_, _e1507);
                                            let _e1509 = hex_a;
                                            let _e1511 = nm_dy;
                                            let _e1512 = hex_rot_v(_e1509.cs3_, _e1511);
                                            let _e1513 = textureSampleGrad(normal_map_tex, normal_map_smp, _e1503.uv3_, _e1508, _e1512);
                                            let _e1520 = hex_rot_t(_e1501.cs3_, ((_e1513.xy * 2f) - vec2(1f)));
                                            _n3_ = _e1520;
                                            let _e1522 = _n1_;
                                            let _e1523 = hex_w_a;
                                            let _e1526 = _n2_;
                                            let _e1527 = hex_w_a;
                                            let _e1531 = _n3_;
                                            let _e1532 = hex_w_a;
                                            nm_dxy = (((_e1522 * _e1523.x) + (_e1526 * _e1527.y)) + (_e1531 * _e1532.z));
                                        }
                                        if true {
                                            break;
                                        }
                                    }
                                    let _e1538 = hex_blend;
                                    if (_e1538 < 0.999f) {
                                        {
                                            let _e1541 = nm_uv;
                                            let _e1542 = nm_dx;
                                            let _e1543 = nm_dy;
                                            let _e1544 = textureSampleGrad(normal_map_tex, normal_map_smp, _e1541, _e1542, _e1543);
                                            let _e1551 = nm_dxy;
                                            let _e1552 = hex_blend;
                                            nm_dxy = mix(((_e1544.xy * 2f) - vec2(1f)), _e1551, vec2(_e1552));
                                        }
                                    }
                                }
                            } else {
                                {
                                    let _e1555 = nm_uv;
                                    let _e1556 = nm_dx;
                                    let _e1557 = nm_dy;
                                    let _e1558 = textureSampleGrad(normal_map_tex, normal_map_smp, _e1555, _e1556, _e1557);
                                    nm_dxy = ((_e1558.xy * 2f) - vec2(1f));
                                }
                            }
                        }
                    } else {
                        {
                            if kMobileFast {
                                let _e1565 = nm_uv;
                                let _e1566 = textureSample(normal_map_tex, normal_map_smp, _e1565);
                                local_41 = _e1566.xy;
                            } else {
                                let _e1568 = nm_uv;
                                let _e1569 = nm_dx;
                                let _e1570 = nm_dy;
                                let _e1571 = textureSampleGrad(normal_map_tex, normal_map_smp, _e1568, _e1569, _e1570);
                                local_41 = _e1571.xy;
                            }
                            let _e1574 = local_41;
                            nm_dxy = ((_e1574 * 2f) - vec2(1f));
                        }
                    }
                    let _e1580 = n_geom;
                    let _e1581 = nm_dp1_;
                    let _e1582 = nm_dp2_;
                    let _e1583 = nm_dx;
                    let _e1584 = nm_dy;
                    let _e1585 = nm_dxy;
                    let _e1586 = perturb_normal_dxy_dp_duv(_e1580, _e1581, _e1582, _e1583, _e1584, _e1585);
                    np = _e1586;
                    let _e1590 = spec_slot_is_norm_b;
                    let _e1591 = layer_b_w;
                    if (_e1590 && (_e1591 > 0.01f)) {
                        {
                            let _e1595 = uv0_dx_quad;
                            let _e1596 = draw;
                            sb_dx = (_e1595 * _e1596.tint.zw);
                            let _e1601 = uv0_dy_quad;
                            let _e1602 = draw;
                            sb_dy = (_e1601 * _e1602.tint.zw);
                            let _e1608 = hex_global_nm;
                            let _e1609 = use_hex;
                            if (_e1608 && _e1609) {
                                {
                                    loop {
                                        {
                                            let _e1611 = hex_b;
                                            let _e1613 = hex_b;
                                            let _e1615 = hex_b;
                                            let _e1617 = sb_dx;
                                            let _e1618 = hex_rot_v(_e1615.cs1_, _e1617);
                                            let _e1619 = hex_b;
                                            let _e1621 = sb_dy;
                                            let _e1622 = hex_rot_v(_e1619.cs1_, _e1621);
                                            let _e1623 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1613.uv1_, _e1618, _e1622);
                                            let _e1630 = hex_rot_t(_e1611.cs1_, ((_e1623.xy * 2f) - vec2(1f)));
                                            _n1_1 = _e1630;
                                            let _e1632 = hex_b;
                                            let _e1634 = hex_b;
                                            let _e1636 = hex_b;
                                            let _e1638 = sb_dx;
                                            let _e1639 = hex_rot_v(_e1636.cs2_, _e1638);
                                            let _e1640 = hex_b;
                                            let _e1642 = sb_dy;
                                            let _e1643 = hex_rot_v(_e1640.cs2_, _e1642);
                                            let _e1644 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1634.uv2_, _e1639, _e1643);
                                            let _e1651 = hex_rot_t(_e1632.cs2_, ((_e1644.xy * 2f) - vec2(1f)));
                                            _n2_1 = _e1651;
                                            let _e1653 = hex_b;
                                            let _e1655 = hex_b;
                                            let _e1657 = hex_b;
                                            let _e1659 = sb_dx;
                                            let _e1660 = hex_rot_v(_e1657.cs3_, _e1659);
                                            let _e1661 = hex_b;
                                            let _e1663 = sb_dy;
                                            let _e1664 = hex_rot_v(_e1661.cs3_, _e1663);
                                            let _e1665 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1655.uv3_, _e1660, _e1664);
                                            let _e1672 = hex_rot_t(_e1653.cs3_, ((_e1665.xy * 2f) - vec2(1f)));
                                            _n3_1 = _e1672;
                                            let _e1674 = _n1_1;
                                            let _e1675 = hex_w_b;
                                            let _e1678 = _n2_1;
                                            let _e1679 = hex_w_b;
                                            let _e1683 = _n3_1;
                                            let _e1684 = hex_w_b;
                                            nm_b_dxy = (((_e1674 * _e1675.x) + (_e1678 * _e1679.y)) + (_e1683 * _e1684.z));
                                        }
                                        if true {
                                            break;
                                        }
                                    }
                                    let _e1690 = hex_blend;
                                    if (_e1690 < 0.999f) {
                                        {
                                            let _e1693 = uv_b_saved;
                                            let _e1694 = sb_dx;
                                            let _e1695 = sb_dy;
                                            let _e1696 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1693, _e1694, _e1695);
                                            let _e1703 = nm_b_dxy;
                                            let _e1704 = hex_blend;
                                            nm_b_dxy = mix(((_e1696.xy * 2f) - vec2(1f)), _e1703, vec2(_e1704));
                                        }
                                    }
                                }
                            } else {
                                {
                                    let _e1707 = uv_b_saved;
                                    let _e1708 = sb_dx;
                                    let _e1709 = sb_dy;
                                    let _e1710 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1707, _e1708, _e1709);
                                    nm_b_dxy = ((_e1710.xy * 2f) - vec2(1f));
                                }
                            }
                            let _e1717 = n_geom;
                            let _e1718 = dp1_quad;
                            let _e1719 = dp2_quad;
                            let _e1720 = sb_dx;
                            let _e1721 = sb_dy;
                            let _e1722 = nm_b_dxy;
                            let _e1723 = perturb_normal_dxy_dp_duv(_e1717, _e1718, _e1719, _e1720, _e1721, _e1722);
                            np_b = _e1723;
                            let _e1725 = np;
                            np_h0_ = _e1725;
                            let _e1727 = np_b;
                            np_h1_ = _e1727;
                            let _e1729 = np_h0_;
                            let _e1730 = np_h1_;
                            let _e1731 = layer_b_w;
                            np_m = mix(_e1729, _e1730, vec3(_e1731));
                            let _e1735 = np_m;
                            let _e1736 = np_m;
                            np_l2_ = dot(_e1735, _e1736);
                            let _e1739 = np_l2_;
                            if (_e1739 > 0.000001f) {
                                let _e1742 = np_m;
                                let _e1743 = np_l2_;
                                local_42 = vec3<f32>((_e1742 * inverseSqrt(_e1743)));
                            } else {
                                let _e1747 = n_geom;
                                local_42 = _e1747;
                            }
                            let _e1749 = local_42;
                            np = _e1749;
                        }
                    }
                    let _e1750 = spec_slot_is_norm_b;
                    let _e1752 = flags;
                    let _e1757 = layer_b_w;
                    let _e1760 = layer_c_w;
                    if ((!(_e1750) && ((_e1752 & kFlagRoad) != 0u)) && ((_e1757 > 0.01f) || (_e1760 > 0.01f))) {
                        {
                            let _e1765 = nm_strength;
                            let _e1768 = layer_b_w;
                            let _e1772 = layer_c_w;
                            nm_strength = (_e1765 * (mix(1f, 0.58f, _e1768) * mix(1f, 0.45f, _e1772)));
                        }
                    }
                    let _e1776 = n_geom;
                    n_h0_ = _e1776;
                    let _e1778 = np;
                    n_h1_ = _e1778;
                    let _e1780 = n_h0_;
                    let _e1781 = n_h1_;
                    let _e1782 = fade_nm;
                    let _e1783 = nm_strength;
                    n_m = mix(_e1780, _e1781, vec3((_e1782 * _e1783)));
                    let _e1788 = n_m;
                    let _e1789 = n_m;
                    n_l2_ = dot(_e1788, _e1789);
                    let _e1792 = n_l2_;
                    if (_e1792 > 0.000001f) {
                        let _e1795 = n_m;
                        let _e1796 = n_l2_;
                        local_43 = vec3<f32>((_e1795 * inverseSqrt(_e1796)));
                    } else {
                        let _e1800 = n_geom;
                        local_43 = _e1800;
                    }
                    let _e1802 = local_43;
                    n_14 = _e1802;
                }
            }
        }
    }
    let _e1806 = flags;
    let _e1811 = spec_slot_is_norm_b;
    let _e1814 = flags;
    let _e1819 = flags;
    let _e1827 = flags;
    let _e1835 = flags;
    let _e1840 = eye_dist;
    has_real_spec = (((((!(kEnvProbe) && ((_e1806 & kFlagSpecMap) != 0u)) && !(_e1811)) && ((_e1814 & kFlagBillboard) == 0u)) && !(((kMobileFast && ((_e1819 & 12u) != 0u)) && ((_e1827 & kFlagNormalMap) != 0u)))) && ((!(kMobileFast) || ((_e1835 & kFlagRoad) != 0u)) || (_e1840 < 48f)));
    let _e1846 = has_real_spec;
    if _e1846 {
        {
            let _e1847 = v_uv0_1;
            let _e1848 = draw;
            sp_uv = (_e1847 * _e1848.tint.xy);
            let _e1853 = uv0_dx_quad;
            let _e1854 = draw;
            sp_dx = (_e1853 * _e1854.tint.xy);
            let _e1859 = uv0_dy_quad;
            let _e1860 = draw;
            sp_dy = (_e1859 * _e1860.tint.xy);
            let _e1868 = frame;
            let _e1874 = use_hex;
            if (((kEnableHexTiling && !(kMobileFast)) && (_e1868.shadow_bias.z > 0.5f)) && _e1874) {
                {
                    loop {
                        {
                            let _e1876 = hex_a;
                            let _e1878 = hex_a;
                            let _e1880 = sp_dx;
                            let _e1881 = hex_rot_v(_e1878.cs1_, _e1880);
                            let _e1882 = hex_a;
                            let _e1884 = sp_dy;
                            let _e1885 = hex_rot_v(_e1882.cs1_, _e1884);
                            let _e1886 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1876.uv1_, _e1881, _e1885);
                            _s1_ = _e1886;
                            let _e1888 = hex_a;
                            let _e1890 = hex_a;
                            let _e1892 = sp_dx;
                            let _e1893 = hex_rot_v(_e1890.cs2_, _e1892);
                            let _e1894 = hex_a;
                            let _e1896 = sp_dy;
                            let _e1897 = hex_rot_v(_e1894.cs2_, _e1896);
                            let _e1898 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1888.uv2_, _e1893, _e1897);
                            _s2_ = _e1898;
                            let _e1900 = hex_a;
                            let _e1902 = hex_a;
                            let _e1904 = sp_dx;
                            let _e1905 = hex_rot_v(_e1902.cs3_, _e1904);
                            let _e1906 = hex_a;
                            let _e1908 = sp_dy;
                            let _e1909 = hex_rot_v(_e1906.cs3_, _e1908);
                            let _e1910 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1900.uv3_, _e1905, _e1909);
                            _s3_ = _e1910;
                            let _e1912 = _s1_;
                            let _e1913 = hex_w_a;
                            let _e1916 = _s2_;
                            let _e1917 = hex_w_a;
                            let _e1921 = _s3_;
                            let _e1922 = hex_w_a;
                            sp_sample = (((_e1912 * _e1913.x) + (_e1916 * _e1917.y)) + (_e1921 * _e1922.z));
                        }
                        if true {
                            break;
                        }
                    }
                    let _e1928 = hex_blend;
                    if (_e1928 < 0.999f) {
                        {
                            let _e1931 = sp_uv;
                            let _e1932 = sp_dx;
                            let _e1933 = sp_dy;
                            let _e1934 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1931, _e1932, _e1933);
                            let _e1935 = sp_sample;
                            let _e1936 = hex_blend;
                            sp_sample = mix(_e1934, _e1935, vec4(_e1936));
                        }
                    }
                }
            } else {
                {
                    if kMobileFast {
                        let _e1939 = sp_uv;
                        let _e1940 = textureSample(spec_map_tex, spec_map_smp, _e1939);
                        local_44 = _e1940;
                    } else {
                        let _e1941 = sp_uv;
                        let _e1942 = sp_dx;
                        let _e1943 = sp_dy;
                        let _e1944 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1941, _e1942, _e1943);
                        local_44 = _e1944;
                    }
                    let _e1946 = local_44;
                    sp_sample = _e1946;
                }
            }
            let _e1947 = sp_sample;
            spec_mask = dot(_e1947.xyz, vec3(0.3333f));
        }
    }
    let _e1958 = flags;
    if ((_e1958 & 1097776u) == 0u) {
        {
            let _e1971 = draw;
            lmp = unpack2x16float(bitcast<u32>(_e1971.params.w));
            let _e1977 = lmp;
            let _e1982 = lmp;
            if ((_e1977.y < -0.01f) && (_e1982.y >= -4.5f)) {
                {
                    let _e1988 = lmp;
                    refl_strength = -(_e1988.y);
                    let _e1991 = flags;
                    let _e1995 = lmp;
                    let _e2000 = lmp;
                    if ((((_e1991 & kFlagLightMap) != 0u) && (_e1995.x > 0.01f)) && (_e2000.x <= 6f)) {
                        let _e2005 = lmp;
                        lm_scale = _e2005.x;
                    }
                }
            } else {
                let _e2007 = flags;
                let _e2011 = lmp;
                let _e2016 = lmp;
                if ((((_e2007 & kFlagLightMap) != 0u) && (_e2011.x > 0.01f)) && (_e2016.x <= 6f)) {
                    {
                        let _e2021 = lmp;
                        lm_scale = _e2021.x;
                        let _e2023 = lmp;
                        let _e2027 = lmp;
                        if ((_e2023.y >= 0f) && (_e2027.y <= 0.5f)) {
                            let _e2032 = lmp;
                            ao_floor = _e2032.y;
                        }
                    }
                }
            }
        }
    }
    let _e2036 = flags;
    let _e2040 = flags;
    if (((_e2036 & kFlagAoMap) != 0u) && ((_e2040 & kFlagBillboard) == 0u)) {
        {
            let _e2045 = ao_floor;
            let _e2047 = ao_floor;
            let _e2049 = v_uv2_1;
            let _e2050 = textureSample(ao_map_tex, ao_map_smp, _e2049);
            ao = (_e2045 + ((1f - _e2047) * _e2050.y));
        }
    }
    let _e2054 = n_14;
    let _e2055 = sun_8;
    ndl = max(dot(_e2054, _e2055), 0f);
    let _e2062 = flags;
    is_bb_shadow = ((_e2062 & kFlagBillboard) != 0u);
    let _e2067 = flags;
    let _e2071 = flags;
    is_flag_cloth = (((_e2067 & kFlagAnimFlag) != 0u) && ((_e2071 & kFlagGrass) == 0u));
    let _e2077 = is_bb_shadow;
    let _e2078 = flags;
    is_fol_soft = (_e2077 || ((_e2078 & kFlagAnimFlag) != 0u));
    let _e2086 = frame;
    if ((kMobileFast && !(kThreeCascades)) && (_e2086.shadow.w <= 1.5f)) {
        local_45 = 240f;
    } else {
        local_45 = 420f;
    }
    let _e2095 = local_45;
    sh_dist_lim = _e2095;
    let _e2097 = shadow_scale;
    let _e2100 = is_bb_shadow;
    let _e2101 = ndl;
    let _e2108 = eye_dist;
    let _e2109 = sh_dist_lim;
    if (((_e2097 > 0.001f) && (_e2100 || (_e2101 > 0f))) && ((!(kMobileFast) || kThreeCascades) || (_e2108 < _e2109))) {
        {
            let _e2113 = is_flag_cloth;
            if _e2113 {
                let _e2114 = v_position_1;
                let _e2115 = up_10;
                let _e2119 = sun_8;
                local_46 = ((_e2114 + (_e2115 * 0.35f)) + (_e2119 * 0.25f));
            } else {
                let _e2123 = v_position_1;
                local_46 = _e2123;
            }
            let _e2125 = local_46;
            sh_pos = _e2125;
            let _e2127 = sh_pos;
            let _e2128 = is_bb_shadow;
            let _e2129 = is_flag_cloth;
            if (_e2128 || _e2129) {
                let _e2131 = up_10;
                local_47 = _e2131;
            } else {
                let _e2132 = n_geom;
                local_47 = _e2132;
            }
            let _e2134 = local_47;
            let _e2135 = is_bb_shadow;
            let _e2137 = is_flag_cloth;
            let _e2140 = blend_1;
            let _e2145 = blend_1;
            let _e2148 = is_bb_shadow;
            let _e2150 = is_flag_cloth;
            let _e2152 = eye_dist;
            let _e2157 = sun_shadow(_e2127, _e2134, ((!(_e2135) && !(_e2137)) && (_e2140 != kCoverage)), (((((kWorldPassMode == 2i) || (_e2145 == kCoverage)) || _e2148) || _e2150) || (kMobileFast && (_e2152 > 24f))));
            s_val = _e2157;
            let _e2159 = is_flag_cloth;
            if _e2159 {
                let _e2162 = s_val;
                local_49 = mix(0.62f, 1f, _e2162);
            } else {
                let _e2164 = is_fol_soft;
                if _e2164 {
                    let _e2167 = s_val;
                    local_48 = mix(0.38f, 1f, _e2167);
                } else {
                    let _e2169 = s_val;
                    local_48 = _e2169;
                }
                let _e2171 = local_48;
                local_49 = _e2171;
            }
            let _e2173 = local_49;
            raw_shade = _e2173;
        }
    }
    let _e2175 = raw_shade;
    let _e2176 = shadow_scale;
    shade = mix(1f, _e2175, _e2176);
    let _e2179 = frame;
    if (_e2179.sun_color.w >= 0f) {
        let _e2184 = frame;
        local_50 = max(_e2184.car_light_top.w, 0.01f);
    } else {
        local_50 = 1f;
    }
    let _e2191 = local_50;
    ibl_amb = _e2191;
    let _e2193 = flags;
    let _e2202 = flags;
    is_prop_pix = (((_e2193 & 896u) != 0u) && ((_e2202 & kFlagBillboard) == 0u));
    let _e2208 = is_fol_soft;
    let _e2209 = flags;
    let _e2214 = is_flag_cloth;
    is_veg_pix = ((_e2208 || ((_e2209 & kFlagGrass) != 0u)) && !(_e2214));
    let _e2218 = frame;
    if (_e2218.ground_color.w >= -0.5f) {
        local_51 = 1f;
    } else {
        local_51 = 0f;
    }
    let _e2227 = local_51;
    let _e2231 = up_10;
    let _e2232 = sun_8;
    let _e2237 = frame;
    day_bounce = ((_e2227 * smoothstep(-0.02f, 0.18f, dot(_e2231, _e2232))) * (1f - clamp(_e2237.sky_color.w, 0f, 1f)));
    let _e2246 = is_veg_pix;
    if _e2246 {
        local_53 = 1.38f;
    } else {
        let _e2248 = is_prop_pix;
        if _e2248 {
            local_52 = 1.28f;
        } else {
            local_52 = 1.22f;
        }
        let _e2252 = local_52;
        local_53 = _e2252;
    }
    let _e2254 = local_53;
    amb_day_gain = _e2254;
    let _e2256 = is_prop_pix;
    let _e2257 = is_veg_pix;
    if (_e2256 || _e2257) {
        let _e2260 = sky_col;
        let _e2263 = gnd_col;
        local_54 = ((0.72f * _e2260) + (0.28f * _e2263));
    } else {
        let _e2266 = gnd_col;
        let _e2267 = sky_col;
        let _e2270 = n_14;
        let _e2271 = up_10;
        local_54 = mix(_e2266, _e2267, vec3((0.5f + (0.5f * dot(_e2270, _e2271)))));
    }
    let _e2278 = local_54;
    let _e2280 = amb_day_gain;
    let _e2281 = day_bounce;
    hemi_amb = (_e2278 * mix(1f, _e2280, _e2281));
    let _e2285 = draw;
    let _e2288 = draw;
    emissive_force = clamp(((_e2285.params.z - floor((_e2288.params.z + 0.01f))) / 0.45f), 0f, 1f);
    let _e2301 = flags;
    has_lm = ((_e2301 & kFlagLightMap) != 0u);
    let _e2306 = flags;
    has_em = ((_e2306 & kFlagEmissiveMap) != 0u);
    let _e2314 = has_lm;
    if _e2314 {
        {
            let _e2315 = frame;
            let _e2318 = emissive_force;
            lm_gain = max(_e2315.sky_color.w, _e2318);
            let _e2321 = lm_gain;
            if (_e2321 > 0.002f) {
                {
                    let _e2324 = v_uv2_1;
                    let _e2325 = sample_light_map_clamp(_e2324);
                    let _e2327 = lm_gain;
                    let _e2328 = lm_scale;
                    lm_irrad = (_e2325.xyz * (_e2327 * _e2328));
                }
            }
        }
    }
    let _e2331 = blend_1;
    let _e2333 = flags;
    let _e2343 = flags;
    is_terrain_or_road = (((_e2331 == kOpaque) && ((_e2333 & 1048588u) != 0u)) && ((_e2343 & 229424u) == 0u));
    let _e2358 = is_terrain_or_road;
    let _e2359 = v_colour_1;
    if (_e2358 && (_e2359.w < 0.995f)) {
        let _e2364 = v_colour_1;
        let _e2366 = v_colour_1;
        local_55 = (_e2364.w * _e2366.w);
    } else {
        local_55 = 1f;
    }
    let _e2371 = local_55;
    vcol_a_dark = _e2371;
    let _e2373 = t_1;
    let _e2375 = vcol_a_dark;
    albedo_shaded = (_e2373.xyz * _e2375);
    let _e2378 = is_prop_pix;
    let _e2380 = is_fol_soft;
    let _e2383 = shadow_scale;
    if ((!(_e2378) && !(_e2380)) && (_e2383 > 0.001f)) {
        let _e2388 = shade;
        let _e2390 = shadow_scale;
        let _e2392 = shadow_ambient_tint(((1f - _e2388) * _e2390));
        local_56 = _e2392;
    } else {
        local_56 = vec3(1f);
    }
    let _e2396 = local_56;
    sh_amb_mod = _e2396;
    let _e2398 = is_veg_pix;
    if _e2398 {
        let _e2399 = ndl;
        let _e2400 = n_14;
        let _e2401 = sun_8;
        local_57 = mix(_e2399, clamp(((dot(_e2400, _e2401) * 0.55f) + 0.45f), 0f, 1f), 0.65f);
    } else {
        let _e2412 = ndl;
        local_57 = _e2412;
    }
    let _e2414 = local_57;
    ndl_eff = _e2414;
    let _e2416 = sun_col;
    let _e2419 = day_bounce;
    let _e2422 = ndl_eff;
    let _e2424 = shade;
    let _e2426 = hemi_amb;
    let _e2427 = sh_amb_mod;
    let _e2430 = ao;
    let _e2432 = lm_irrad;
    light = ((((((_e2416 * mix(1f, 1.18f, _e2419)) * _e2422) * _e2424) + (_e2426 * _e2427)) * _e2430) + _e2432);
    let _e2435 = albedo_shaded;
    let _e2436 = light;
    let _e2438 = draw;
    colour_4 = ((_e2435 * _e2436) * _e2438.up.w);
    let _e2451 = flags;
    let _e2456 = flags;
    is_road_pix = (((kWorldPassMode != 2i) && ((_e2451 & kFlagRoad) != 0u)) && ((_e2456 & kFlagBillboard) == 0u));
    let _e2462 = is_road_pix;
    if _e2462 {
        {
            let _e2464 = t_1;
            inv_b = (1f / max(_e2464.z, 0.02f));
            let _e2470 = t_1;
            let _e2472 = inv_b;
            rb_ratio = (_e2470.x * _e2472);
            let _e2475 = t_1;
            let _e2477 = inv_b;
            gb_ratio = (_e2475.y * _e2477);
            let _e2480 = t_1;
            let _e2482 = t_1;
            rg_ratio = (_e2480.x / max(_e2482.y, 0.02f));
            let _e2490 = rb_ratio;
            let _e2494 = gb_ratio;
            let _e2500 = rg_ratio;
            ochre_mask = ((smoothstep(1.3f, 1.85f, _e2490) * smoothstep(1.1f, 1.42f, _e2494)) * (1f - smoothstep(1.75f, 2.35f, _e2500)));
            let _e2505 = has_real_spec;
            if _e2505 {
                let _e2506 = ochre_mask;
                local_58 = (_e2506 * 0.78f);
            } else {
                let _e2509 = ochre_mask;
                local_58 = _e2509;
            }
            let _e2511 = local_58;
            dirt_road = _e2511;
            let _e2515 = dirt_road;
            road_asphalt_w = (1f - (0.86f * _e2515));
            let _e2521 = layer_b_w;
            let _e2525 = layer_c_w;
            let _e2528 = road_asphalt_w;
            road_layer_spec = ((mix(1f, 0.4f, _e2521) * mix(1f, 0.26f, _e2525)) * _e2528);
            let _e2532 = layer_b_w;
            let _e2536 = layer_c_w;
            let _e2541 = dirt_road;
            road_layer_gloss = ((mix(1f, 0.34f, _e2532) * mix(1f, 0.22f, _e2536)) * mix(1f, 0.25f, _e2541));
            if kEnableSsr {
                let _e2546 = spec_mask;
                let _e2549 = road_spec_mod;
                let _e2551 = road_layer_spec;
                surf_gloss = clamp((((0.18f + (0.24f * _e2546)) * _e2549) * _e2551), 0.02f, 0.44f);
            }
            let _e2559 = up_10;
            let _e2560 = sun_8;
            let _e2564 = frame;
            road_day = (smoothstep(-0.04f, 0.16f, dot(_e2559, _e2560)) * (1f - clamp(_e2564.sky_color.w, 0f, 1f)));
            let _e2573 = road_day;
            if (_e2573 > 0.001f) {
                {
                    let _e2576 = n_14;
                    let _e2577 = view;
                    nv_road = clamp(dot(_e2576, _e2577), 0f, 1f);
                    let _e2583 = view;
                    let _e2585 = n_14;
                    road_refl_dir = reflect(-(_e2583), _e2585);
                    let _e2588 = road_refl_dir;
                    let _e2589 = sun_8;
                    rs_dot = max(dot(_e2588, _e2589), 0f);
                    let _e2594 = rs_dot;
                    let _e2595 = rs_dot;
                    rs2_ = (_e2594 * _e2595);
                    if kMobileFast {
                        let _e2598 = rs2_;
                        let _e2599 = rs2_;
                        local_59 = (_e2598 * _e2599);
                    } else {
                        let _e2601 = rs_dot;
                        local_59 = pow(_e2601, 4.5f);
                    }
                    let _e2605 = local_59;
                    road_sun_align = _e2605;
                    let _e2607 = gnd_col;
                    let _e2608 = sky_col;
                    let _e2612 = ibl_amb;
                    let _e2616 = frame;
                    let _e2622 = frame;
                    let _e2627 = sun_col;
                    let _e2631 = road_sun_align;
                    road_env_col = mix((((mix(_e2607, _e2608, vec3(0.58f)) * _e2612) * 1.05f) + (_e2616.fog_color.xyz * 0.2f)), max((_e2622.fog_scatter.xyz * 1.35f), (_e2627 * 0.85f)), vec3(_e2631));
                    let _e2636 = nv_road;
                    omv_rd = (1f - _e2636);
                    let _e2639 = omv_rd;
                    let _e2640 = omv_rd;
                    omv_rd2_ = (_e2639 * _e2640);
                    let _e2645 = omv_rd2_;
                    let _e2646 = omv_rd2_;
                    let _e2650 = road_layer_spec;
                    let _e2652 = road_spec_mod;
                    let _e2656 = shade;
                    let _e2659 = ao;
                    let _e2661 = road_day;
                    road_env_fres = ((((((0.02f + (0.13f * (_e2645 * _e2646))) * _e2650) * _e2652) * mix(0.2f, 1f, _e2656)) * _e2659) * _e2661);
                    let _e2664 = colour_4;
                    let _e2665 = road_env_col;
                    let _e2666 = road_env_fres;
                    let _e2668 = draw;
                    colour_4 = (_e2664 + ((_e2665 * _e2666) * _e2668.up.w));
                }
            }
        }
    }
    let _e2677 = refl_strength;
    let _e2681 = flags;
    if (((kWorldPassMode != 2i) && (_e2677 > 0.01f)) && ((_e2681 & kFlagBillboard) == 0u)) {
        {
            let _e2688 = spec_mask;
            refl_mask = mix(0.75f, 1f, sqrt(clamp(_e2688, 0f, 1f)));
            let _e2694 = is_road_pix;
            if (kEnableSsr && !(_e2694)) {
                let _e2699 = refl_mask;
                surf_gloss = clamp((0.32f + (0.36f * _e2699)), 0.3f, 0.68f);
            }
            let _e2705 = n_14;
            let _e2706 = view;
            nv_r = clamp(dot(_e2705, _e2706), 0f, 1f);
            let _e2712 = view;
            let _e2714 = n_14;
            r_dir = reflect(-(_e2712), _e2714);
            let _e2717 = r_dir;
            let _e2718 = up_10;
            r_up = dot(_e2717, _e2718);
            let _e2721 = r_up;
            if (_e2721 < 0.04f) {
                let _e2724 = r_dir;
                let _e2725 = up_10;
                let _e2727 = r_up;
                r_dir = normalize((_e2724 + (_e2725 * (0.04f - _e2727))));
            }
            let _e2734 = refl_strength;
            refl_mip = mix(2.5f, 1.2f, clamp((_e2734 * 0.45f), 0f, 1f));
            let _e2742 = frame;
            let _e2748 = eye_dist;
            if ((_e2742.shadow_far_bias.z > 0.5f) && (!(kMobileFast) || (_e2748 < 120f))) {
                let _e2753 = r_dir;
                let _e2754 = render_to_game_dir(_e2753);
                let _e2755 = refl_mip;
                let _e2756 = textureSampleLevel(environment_tex, environment_smp, _e2754, _e2755);
                let _e2759 = sanitize_hdr(_e2756.xyz, 32f);
                local_60 = _e2759;
            } else {
                let _e2760 = gnd_col;
                let _e2761 = sky_col;
                let _e2765 = r_dir;
                let _e2766 = up_10;
                let _e2771 = ibl_amb;
                local_60 = (mix(_e2760, _e2761, vec3(smoothstep(-0.08f, 0.35f, dot(_e2765, _e2766)))) * _e2771);
            }
            let _e2774 = local_60;
            env_refl = _e2774;
            let _e2776 = n_14;
            let _e2777 = up_10;
            up_fac = clamp(((dot(_e2776, _e2777) * 0.5f) + 0.5f), 0f, 1f);
            let _e2787 = gnd_col;
            let _e2788 = sky_col;
            let _e2791 = up_fac;
            let _e2796 = ibl_amb;
            bounce_floor = ((mix(_e2787, _e2788, vec3((0.25f + (0.55f * _e2791)))) * _e2796) * 0.72f);
            let _e2801 = env_refl;
            let _e2802 = bounce_floor;
            env_refl = max(_e2801, _e2802);
            let _e2805 = nv_r;
            omv_r = (1f - _e2805);
            let _e2810 = omv_r;
            let _e2811 = omv_r;
            let _e2813 = omv_r;
            let _e2817 = refl_mask;
            let _e2819 = refl_strength;
            fres_refl = (((0.15f + (0.65f * ((_e2810 * _e2811) * _e2813))) * _e2817) * clamp((_e2819 * 0.42f), 0.18f, 0.88f));
            let _e2827 = hemi_amb;
            let _e2830 = up_fac;
            let _e2834 = refl_mask;
            satin_sheen = ((_e2827 * (0.07f + (0.08f * _e2830))) * _e2834);
            let _e2837 = colour_4;
            let _e2838 = env_refl;
            let _e2839 = fres_refl;
            let _e2843 = shade;
            let _e2846 = satin_sheen;
            let _e2848 = ao;
            let _e2850 = draw;
            colour_4 = (_e2837 + (((((_e2838 * _e2839) * mix(0.62f, 1f, _e2843)) + _e2846) * _e2848) * _e2850.up.w));
        }
    }
    let _e2855 = ndl;
    let _e2858 = flags;
    if ((_e2855 > 0f) && ((_e2858 & kFlagBillboard) == 0u)) {
        {
            let _e2863 = n_14;
            n_hp = _e2863;
            let _e2865 = view;
            v_hp = _e2865;
            let _e2867 = sun_8;
            s_hp = _e2867;
            let _e2869 = v_hp;
            let _e2870 = s_hp;
            let _e2871 = safe_half_vec(_e2869, _e2870);
            h_v = _e2871;
            let _e2873 = n_hp;
            let _e2874 = v_hp;
            nv_s = clamp(dot(_e2873, _e2874), 0f, 1f);
            let _e2881 = nv_s;
            omv_s = (1f - _e2881);
            let _e2884 = omv_s;
            let _e2885 = omv_s;
            omv_s2_ = (_e2884 * _e2885);
            let _e2888 = is_road_pix;
            if _e2888 {
                {
                    let _e2889 = frame;
                    if (_e2889.track_road_rotor.x > 0.01f) {
                        let _e2894 = frame;
                        local_61 = _e2894.track_road_rotor.x;
                    } else {
                        local_61 = 0.6f;
                    }
                    let _e2899 = local_61;
                    road_spec_scale = _e2899;
                    let _e2901 = frame;
                    if (_e2901.track_road_rotor.y >= 4f) {
                        let _e2906 = frame;
                        local_62 = _e2906.track_road_rotor.y;
                    } else {
                        local_62 = 24f;
                    }
                    let _e2911 = local_62;
                    road_gloss = _e2911;
                    let _e2913 = flags;
                    if ((_e2913 & 16400u) == 0u) {
                        {
                            let _e2920 = draw;
                            rp = unpack2x16float(bitcast<u32>(_e2920.params.w));
                            let _e2926 = rp;
                            let _e2930 = rp;
                            let _e2935 = rp;
                            let _e2940 = rp;
                            if ((((_e2926.x > 0.01f) && (_e2930.x <= 4f)) && (_e2935.y >= 4f)) && (_e2940.y <= 256f)) {
                                {
                                    let _e2945 = rp;
                                    road_spec_scale = _e2945.x;
                                    let _e2947 = rp;
                                    road_gloss = _e2947.y;
                                }
                            }
                        }
                    }
                    let _e2949 = road_spec_scale;
                    let _e2950 = frame;
                    road_spec_scale = (_e2949 * clamp(_e2950.track_road_rotor.z, 0.1f, 3f));
                    if kMobileFast {
                        local_63 = 48f;
                    } else {
                        local_63 = 96f;
                    }
                    let _e2960 = local_63;
                    let _e2962 = eye_dist;
                    aa_gloss_cap = mix(_e2960, 18f, clamp((_e2962 / 90f), 0f, 1f));
                    let _e2970 = road_gloss;
                    let _e2971 = road_layer_gloss;
                    let _e2975 = aa_gloss_cap;
                    eff_gloss = min(max((_e2970 * _e2971), 6f), _e2975);
                    if kMobileFast {
                        let _e2980 = omv_s2_;
                        let _e2981 = omv_s2_;
                        local_64 = (_e2980 * _e2981);
                    } else {
                        let _e2983 = omv_s;
                        local_64 = pow(_e2983, 3.5f);
                    }
                    let _e2987 = local_64;
                    fres_r = (0.05f + (0.42f * _e2987));
                    let _e2991 = n_hp;
                    let _e2992 = h_v;
                    nh_r = clamp(dot(_e2991, _e2992), 0f, 1f);
                    let _e2998 = nh_r;
                    let _e2999 = nh_r;
                    nh_r2_ = (_e2998 * _e2999);
                    let _e3004 = ndl;
                    let _e3008 = ndl;
                    road_sun_vis = (smoothstep(0f, 0.14f, _e3004) * mix(0.55f, 1f, _e3008));
                    if kMobileFast {
                        let _e3012 = nh_r2_;
                        let _e3013 = nh_r2_;
                        local_65 = (_e3012 * _e3013);
                    } else {
                        let _e3015 = nh_r;
                        let _e3016 = eff_gloss;
                        let _e3021 = safe_spec_pow(_e3015, max((_e3016 * 0.18f), 3.5f));
                        local_65 = _e3021;
                    }
                    let _e3023 = local_65;
                    broad_spec = _e3023;
                    let _e3025 = nh_r;
                    let _e3026 = eff_gloss;
                    let _e3027 = safe_spec_pow(_e3025, _e3026);
                    let _e3030 = broad_spec;
                    let _e3034 = road_spec_scale;
                    let _e3038 = road_layer_spec;
                    let _e3040 = fres_r;
                    let _e3042 = spec_mask;
                    let _e3044 = road_spec_mod;
                    let _e3046 = road_sun_vis;
                    let _e3048 = shade;
                    spec_r = (((((((((_e3027 * 0.68f) + (_e3030 * 0.26f)) * (_e3034 / 0.72f)) * _e3038) * _e3040) * _e3042) * _e3044) * _e3046) * _e3048);
                    let _e3051 = spec_r;
                    if kMobileFast {
                        local_66 = 1.15f;
                    } else {
                        local_66 = 2.2f;
                    }
                    let _e3055 = local_66;
                    spec_r = min(_e3051, _e3055);
                    let _e3057 = colour_4;
                    let _e3058 = sun_col;
                    let _e3059 = spec_r;
                    let _e3062 = draw;
                    colour_4 = (_e3057 + ((_e3058 * f32(_e3059)) * _e3062.up.w));
                }
            } else {
                let _e3069 = refl_strength;
                if ((kWorldPassMode != 2i) && (_e3069 > 0.01f)) {
                    {
                        let _e3073 = n_hp;
                        let _e3074 = h_v;
                        nh_g = clamp(dot(_e3073, _e3074), 0f, 1f);
                        let _e3082 = omv_s2_;
                        let _e3083 = omv_s;
                        fres_g = (0.14f + (0.48f * (_e3082 * _e3083)));
                        let _e3088 = nh_g;
                        let _e3090 = safe_spec_pow(_e3088, 6.5f);
                        let _e3093 = nh_g;
                        let _e3095 = safe_spec_pow(_e3093, 36f);
                        let _e3099 = fres_g;
                        let _e3101 = refl_mask;
                        let _e3103 = ndl;
                        let _e3105 = shade;
                        spec_g = ((((((_e3090 * 0.42f) + (_e3095 * 0.48f)) * _e3099) * _e3101) * _e3103) * _e3105);
                        let _e3108 = colour_4;
                        let _e3109 = sun_col;
                        let _e3110 = spec_g;
                        let _e3113 = draw;
                        colour_4 = (_e3108 + ((_e3109 * f32(_e3110)) * _e3113.up.w));
                    }
                } else {
                    let _e3118 = has_real_spec;
                    if _e3118 {
                        {
                            let _e3120 = t_1;
                            inv_bt = (1f / max(_e3120.z, 0.02f));
                            let _e3128 = t_1;
                            let _e3130 = inv_bt;
                            let _e3135 = t_1;
                            let _e3137 = inv_bt;
                            let _e3144 = t_1;
                            let _e3146 = t_1;
                            ochre_t = ((smoothstep(1.3f, 1.85f, (_e3128.x * _e3130)) * smoothstep(1.1f, 1.42f, (_e3135.y * _e3137))) * (1f - smoothstep(1.75f, 2.35f, (_e3144.x / max(_e3146.y, 0.02f)))));
                            let _e3157 = ochre_t;
                            matte_soil = mix(1f, 0.52f, _e3157);
                            let _e3162 = layer_b_w;
                            let _e3166 = layer_c_w;
                            let _e3169 = matte_soil;
                            terrain_layer_spec = ((mix(1f, 0.5f, _e3162) * mix(1f, 0.36f, _e3166)) * _e3169);
                            let _e3174 = layer_b_w;
                            let _e3177 = layer_c_w;
                            let _e3187 = ochre_t;
                            terrain_layer_gloss = (mix(14f, 8f, clamp(((_e3174 * 0.72f) + (_e3177 * 0.88f)), 0f, 1f)) * mix(1f, 0.45f, _e3187));
                            if kEnableSsr {
                                let _e3193 = spec_mask;
                                let _e3196 = terrain_layer_spec;
                                surf_gloss = clamp(((0.05f + (0.08f * _e3193)) * _e3196), 0f, 0.13f);
                            }
                            let _e3203 = omv_s2_;
                            let _e3204 = omv_s2_;
                            fres = (0.03f + (0.12f * (_e3203 * _e3204)));
                            let _e3209 = n_hp;
                            let _e3210 = h_v;
                            let _e3212 = terrain_layer_gloss;
                            let _e3213 = safe_spec_pow(dot(_e3209, _e3210), _e3212);
                            let _e3214 = fres;
                            let _e3216 = spec_mask;
                            let _e3218 = terrain_layer_spec;
                            let _e3220 = ndl;
                            let _e3222 = shade;
                            spec = ((((((_e3213 * _e3214) * _e3216) * _e3218) * _e3220) * _e3222) * 0.22f);
                            let _e3227 = colour_4;
                            let _e3228 = sun_col;
                            let _e3229 = spec;
                            let _e3232 = draw;
                            colour_4 = (_e3227 + ((_e3228 * f32(_e3229)) * _e3232.up.w));
                        }
                    }
                }
            }
        }
    }
    if kMobileFast {
        if (kWorldPassMode == 2i) {
            local_67 = 2i;
        } else {
            local_67 = 4i;
        }
        let _e3242 = local_67;
        local_68 = _e3242;
    } else {
        local_68 = 24i;
    }
    let _e3245 = local_68;
    hl_cap = _e3245;
    let _e3247 = headlights;
    let _e3253 = hl_cap;
    hl_count = min(i32((_e3247.count_night.x + 0.5f)), _e3253);
    let _e3256 = headlights;
    hl_night = _e3256.count_night.y;
    if (kWorldPassMode == 2i) {
        local_69 = 42f;
    } else {
        local_69 = 75f;
    }
    let _e3265 = local_69;
    hl_max_dist = _e3265;
    let _e3270 = hl_count;
    let _e3274 = hl_night;
    if kMobileFast {
        local_70 = 0.02f;
    } else {
        local_70 = 0.004f;
    }
    let _e3278 = local_70;
    let _e3282 = eye_dist;
    let _e3283 = hl_max_dist;
    let _e3285 = flags;
    if ((((!(kEnvProbe) && !(kWorldDayOnly)) && (_e3270 > 0i)) && (_e3274 > _e3278)) && (!(kMobileFast) || ((_e3282 < _e3283) && ((_e3285 & kFlagBillboard) == 0u)))) {
        {
            loop {
                let _e3297 = i_4;
                let _e3298 = hl_count;
                if !((_e3297 < _e3298)) {
                    break;
                }
                {
                    let _e3304 = i_4;
                    let _e3307 = headlights.beams[_e3304];
                    origin = _e3307.origin_range.xyz;
                    let _e3311 = i_4;
                    let _e3314 = headlights.beams[_e3311];
                    range = _e3314.origin_range.w;
                    let _e3318 = v_position_1;
                    let _e3319 = origin;
                    to_p = (_e3318 - _e3319);
                    let _e3322 = to_p;
                    let _e3323 = to_p;
                    d2_ = dot(_e3322, _e3323);
                    let _e3326 = d2_;
                    let _e3327 = range;
                    let _e3328 = range;
                    let _e3331 = d2_;
                    if ((_e3326 >= (_e3327 * _e3328)) || (_e3331 < 0.04f)) {
                        continue;
                    }
                    let _e3335 = i_4;
                    let _e3338 = headlights.beams[_e3335];
                    bdir = _e3338.dir_power.xyz;
                    let _e3342 = to_p;
                    let _e3343 = bdir;
                    fwd_dot = dot(_e3342, _e3343);
                    let _e3346 = fwd_dot;
                    if (_e3346 <= 0.15f) {
                        continue;
                    }
                    let _e3349 = i_4;
                    let _e3352 = headlights.beams[_e3349];
                    let _e3354 = v_position_1;
                    c_13 = (_e3352.proj * vec4<f32>(_e3354.x, _e3354.y, _e3354.z, 1f));
                    let _e3362 = c_13;
                    if (_e3362.w <= 0.05f) {
                        continue;
                    }
                    let _e3366 = c_13;
                    let _e3368 = c_13;
                    buv = (((_e3366.xy / vec2(_e3368.w)) * 0.5f) + vec2(0.5f));
                    let _e3378 = buv;
                    let _e3382 = buv;
                    let _e3387 = buv;
                    let _e3392 = buv;
                    if ((((_e3378.x <= 0f) || (_e3382.x >= 1f)) || (_e3387.y <= 0f)) || (_e3392.y >= 1f)) {
                        continue;
                    }
                    let _e3397 = buv;
                    let _e3398 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e3397);
                    ck = _e3398;
                    let _e3400 = ck;
                    let _e3402 = ck;
                    let _e3405 = ck;
                    let _e3408 = ck;
                    pattern = (max(max(_e3400.x, _e3402.y), _e3405.z) * max(_e3408.w, 0.25f));
                    let _e3414 = d2_;
                    dist = sqrt(_e3414);
                    let _e3418 = dist;
                    let _e3419 = range;
                    att_u = clamp(f32((1f - (_e3418 / _e3419))), 0f, 1f);
                    if kMobileFast {
                        let _e3427 = att_u;
                        let _e3428 = att_u;
                        local_71 = (_e3427 * sqrt(_e3428));
                    } else {
                        let _e3431 = att_u;
                        local_71 = pow(_e3431, 1.42f);
                    }
                    let _e3435 = local_71;
                    att = _e3435;
                    let _e3439 = buv;
                    let _e3445 = buv;
                    let _e3452 = buv;
                    let _e3459 = buv;
                    edge = (((smoothstep(0f, 0.16f, _e3439.x) * (1f - smoothstep(0.84f, 1f, _e3445.x))) * smoothstep(0f, 0.14f, _e3452.y)) * (1f - smoothstep(0.86f, 1f, _e3459.y)));
                    let _e3465 = n_14;
                    let _e3466 = to_p;
                    let _e3468 = dist;
                    nl_hl = dot(_e3465, vec3<f32>((-(_e3466) / vec3(_e3468))));
                    let _e3477 = nl_hl;
                    let _e3481 = nl_hl;
                    facing = (smoothstep(-0.05f, 0.04f, _e3477) * mix(0.32f, 1f, clamp(_e3481, 0f, 1f)));
                    let _e3488 = hl_sum;
                    let _e3489 = i_4;
                    let _e3492 = headlights.beams[_e3489];
                    let _e3500 = pattern;
                    let _e3502 = att;
                    let _e3504 = edge;
                    let _e3506 = facing;
                    let _e3508 = i_4;
                    let _e3511 = headlights.beams[_e3508];
                    hl_sum = (_e3488 + ((((((_e3492.color.xyz * vec3<f32>(1f, 0.98f, 0.94f)) * _e3500) * _e3502) * _e3504) * _e3506) * _e3511.dir_power.w));
                }
                continuing {
                    let _e3301 = i_4;
                    i_4 = (_e3301 + 1i);
                }
            }
            let _e3516 = hl_sum;
            let _e3519 = hl_sum;
            hl_sum = (_e3516 / (vec3(1f) + (_e3519 * 0.14f)));
            let _e3524 = is_road_pix;
            if _e3524 {
                let _e3525 = hl_sum;
                let _e3527 = road_layer_spec;
                let _e3529 = road_spec_mod;
                let _e3531 = spec_mask;
                local_72 = (_e3525 * (((0.12f * _e3527) * _e3529) * max(_e3531, 0.35f)));
            } else {
                local_72 = vec3(0f);
            }
            let _e3539 = local_72;
            hl_road_spec = _e3539;
            let _e3541 = colour_4;
            let _e3542 = albedo_shaded;
            let _e3543 = hl_sum;
            let _e3545 = hl_road_spec;
            let _e3547 = hl_night;
            let _e3549 = draw;
            colour_4 = (_e3541 + ((((_e3542 * _e3543) + _e3545) * _e3547) * _e3549.up.w));
        }
    }
    if kMobileFast {
        local_73 = 2i;
    } else {
        local_73 = 6i;
    }
    let _e3557 = local_73;
    dyn_cap = _e3557;
    let _e3559 = frame;
    let _e3566 = dyn_cap;
    dyn_count = clamp(i32((_e3559.dyn_light_meta.x + 0.5f)), 0i, _e3566);
    let _e3572 = dyn_count;
    let _e3576 = flags;
    if (((!(kEnvProbe) && !(kWorldDayOnly)) && (_e3572 > 0i)) && ((_e3576 & kFlagBillboard) == 0u)) {
        {
            let _e3587 = is_road_pix;
            if _e3587 {
                local_74 = 24f;
            } else {
                local_74 = 14f;
            }
            let _e3591 = local_74;
            w_spec_pow = _e3591;
            let _e3593 = is_road_pix;
            if _e3593 {
                let _e3595 = road_layer_spec;
                let _e3597 = road_spec_mod;
                let _e3599 = spec_mask;
                local_77 = (((0.28f * _e3595) * _e3597) * _e3599);
            } else {
                let _e3601 = refl_strength;
                if (_e3601 > 0.01f) {
                    let _e3605 = refl_mask;
                    local_76 = (0.35f * _e3605);
                } else {
                    let _e3607 = has_real_spec;
                    if _e3607 {
                        let _e3609 = spec_mask;
                        local_75 = (0.12f * _e3609);
                    } else {
                        local_75 = 0f;
                    }
                    let _e3613 = local_75;
                    local_76 = _e3613;
                }
                let _e3615 = local_76;
                local_77 = _e3615;
            }
            let _e3617 = local_77;
            w_spec_gain = _e3617;
            let _e3619 = frame;
            if (_e3619.ground_color.w >= -0.5f) {
                local_78 = 1f;
            } else {
                local_78 = 0f;
            }
            let _e3628 = local_78;
            let _e3631 = up_10;
            let _e3632 = sun_8;
            let _e3637 = frame;
            day_sun_w = ((_e3628 * smoothstep(0.06f, 0.3f, dot(_e3631, _e3632))) * (1f - clamp(_e3637.sky_color.w, 0f, 1f)));
            loop {
                let _e3648 = i_5;
                let _e3649 = dyn_count;
                if !((_e3648 < _e3649)) {
                    break;
                }
                {
                    let _e3655 = i_5;
                    let _e3658 = frame.dyn_light_pos[_e3655];
                    lpos = _e3658.xyz;
                    let _e3661 = i_5;
                    let _e3664 = frame.dyn_light_pos[_e3661];
                    radius = max(_e3664.w, 0.5f);
                    let _e3669 = lpos;
                    let _e3670 = v_position_1;
                    to_l = (_e3669 - _e3670);
                    let _e3673 = to_l;
                    let _e3674 = to_l;
                    d2_1 = dot(_e3673, _e3674);
                    let _e3677 = radius;
                    let _e3678 = radius;
                    r2_ = (_e3677 * _e3678);
                    let _e3681 = d2_1;
                    let _e3682 = r2_;
                    let _e3684 = d2_1;
                    if ((_e3681 >= _e3682) || (_e3684 < 0.0001f)) {
                        continue;
                    }
                    let _e3688 = d2_1;
                    dist_1 = sqrt(_e3688);
                    let _e3691 = to_l;
                    let _e3692 = dist_1;
                    L = vec3<f32>((_e3691 / vec3(_e3692)));
                    let _e3697 = n_14;
                    let _e3698 = L;
                    ndl_l = max(dot(_e3697, _e3698), 0f);
                    let _e3703 = ndl_l;
                    if (_e3703 <= 0.001f) {
                        continue;
                    }
                    let _e3706 = d2_1;
                    let _e3707 = r2_;
                    ratio = f32((_e3706 / _e3707));
                    let _e3712 = ratio;
                    let _e3713 = ratio;
                    win = clamp((1f - (_e3712 * _e3713)), 0f, 1f);
                    let _e3720 = win;
                    let _e3721 = win;
                    let _e3725 = d2_1;
                    att_1 = ((_e3720 * _e3721) / f32((1f + (0.28f * _e3725))));
                    let _e3731 = i_5;
                    let _e3734 = frame.dyn_light_col[_e3731];
                    raw_lc = _e3734.xyz;
                    let _e3737 = raw_lc;
                    let _e3739 = raw_lc;
                    let _e3744 = raw_lc;
                    let _e3746 = raw_lc;
                    is_red_brake = ((_e3737.x > (_e3739.y * 4.5f)) && (_e3744.x > (_e3746.z * 6f)));
                    let _e3753 = is_red_brake;
                    if _e3753 {
                        let _e3756 = day_sun_w;
                        local_79 = mix(1f, 0.05f, _e3756);
                    } else {
                        let _e3760 = day_sun_w;
                        local_79 = mix(1f, 0.65f, _e3760);
                    }
                    let _e3763 = local_79;
                    dyn_day_atten = _e3763;
                    let _e3765 = raw_lc;
                    let _e3766 = att_1;
                    let _e3767 = dyn_day_atten;
                    lcol = (_e3765 * (_e3766 * _e3767));
                    let _e3771 = dyn_diff;
                    let _e3772 = lcol;
                    let _e3773 = ndl_l;
                    dyn_diff = (_e3771 + (_e3772 * _e3773));
                    let _e3777 = w_spec_gain;
                    if (!(kMobileFast) && (_e3777 > 0.005f)) {
                        {
                            let _e3781 = L;
                            let _e3782 = view;
                            let _e3783 = safe_half_vec(_e3781, _e3782);
                            H_l = _e3783;
                            let _e3785 = n_14;
                            let _e3786 = H_l;
                            nh_l = clamp(dot(_e3785, _e3786), 0f, 1f);
                            let _e3792 = i_5;
                            let _e3795 = frame.dyn_light_col[_e3792];
                            spec_s = max(_e3795.w, 0f);
                            let _e3800 = dyn_spec;
                            let _e3801 = lcol;
                            let _e3802 = nh_l;
                            let _e3803 = w_spec_pow;
                            let _e3804 = safe_spec_pow(_e3802, _e3803);
                            let _e3807 = w_spec_gain;
                            let _e3808 = ndl_l;
                            let _e3810 = spec_s;
                            dyn_spec = (_e3800 + ((_e3801 * f32(_e3804)) * ((_e3807 * _e3808) * _e3810)));
                        }
                    }
                }
                continuing {
                    let _e3652 = i_5;
                    i_5 = (_e3652 + 1i);
                }
            }
            let _e3814 = colour_4;
            let _e3815 = albedo_shaded;
            let _e3816 = dyn_diff;
            let _e3818 = dyn_spec;
            let _e3820 = ao;
            let _e3822 = draw;
            colour_4 = (_e3814 + ((((_e3815 * _e3816) + _e3818) * _e3820) * _e3822.up.w));
        }
    }
    let _e3827 = has_em;
    if _e3827 {
        {
            let _e3828 = v_emissive_thresh_1;
            let _e3831 = v_emissive_thresh_1;
            let _e3834 = frame;
            lit_flag = smoothstep((_e3828 - 0.04f), (_e3831 + 0.04f), _e3834.sky_color.w);
            let _e3839 = lit_flag;
            let _e3840 = emissive_force;
            em_gain = max(_e3839, _e3840);
            let _e3843 = em_gain;
            if (_e3843 > 0.002f) {
                {
                    let _e3846 = v_uv0_1;
                    let _e3847 = draw;
                    em_uv = (_e3846 * _e3847.tint.xy);
                    let _e3852 = has_lm;
                    if _e3852 {
                        let _e3853 = em_uv;
                        let _e3854 = textureSample(layer_c_tex, layer_c_smp, _e3853);
                        local_80 = _e3854.xyz;
                    } else {
                        let _e3856 = em_uv;
                        let _e3857 = textureSample(light_map_tex, light_map_smp, _e3856);
                        local_80 = _e3857.xyz;
                    }
                    let _e3860 = local_80;
                    em = _e3860;
                    let _e3862 = colour_4;
                    let _e3863 = em;
                    let _e3864 = em_gain;
                    let _e3867 = frame;
                    let _e3872 = draw;
                    colour_4 = (_e3862 + (((_e3863 * _e3864) * (1.6f * _e3867.mat_water_shallow.w)) * _e3872.up.w));
                }
            }
        }
    }
    let _e3881 = frame;
    let _e3888 = has_lm;
    let _e3889 = has_em;
    if (((!(kWorldDayOnly) && (kWorldPassMode != 2i)) && (_e3881.ground_color.w < -0.5f)) && (_e3888 || _e3889)) {
        {
            let _e3892 = draw;
            ip = unpack2x16float(bitcast<u32>(_e3892.params.w));
            let _e3898 = frame;
            amb = _e3898.ambient_color.xyz;
            let _e3902 = has_lm;
            if _e3902 {
                {
                    let _e3903 = flags;
                    if ((_e3903 & kFlagAoMap) != 0u) {
                        let _e3907 = v_uv2_1;
                        let _e3908 = textureSample(ao_map_tex, ao_map_smp, _e3907);
                        local_81 = _e3908.y;
                    } else {
                        local_81 = 1f;
                    }
                    let _e3912 = local_81;
                    ao_i = _e3912;
                    let _e3914 = t_1;
                    let _e3916 = ip;
                    let _e3919 = v_uv2_1;
                    let _e3920 = sample_light_map_clamp(_e3919);
                    let _e3922 = ao_i;
                    let _e3925 = amb;
                    colour_4 = ((_e3914.xyz * _e3916.x) * (_e3920.xyz + ((_e3922 + 0.05f) * _e3925)));
                    let _e3929 = has_em;
                    if _e3929 {
                        let _e3930 = colour_4;
                        let _e3931 = v_uv0_1;
                        let _e3932 = draw;
                        let _e3936 = textureSample(layer_c_tex, layer_c_smp, (_e3931 * _e3932.tint.xy));
                        let _e3938 = ip;
                        colour_4 = (_e3930 + (_e3936.xyz * _e3938.x));
                    }
                }
            } else {
                {
                    let _e3942 = t_1;
                    let _e3944 = ip;
                    let _e3947 = amb;
                    let _e3949 = v_uv0_1;
                    let _e3950 = draw;
                    let _e3954 = textureSample(light_map_tex, light_map_smp, (_e3949 * _e3950.tint.xy));
                    let _e3956 = ip;
                    colour_4 = (((_e3942.xyz * _e3944.x) * _e3947) + (_e3954.xyz * _e3956.x));
                }
            }
            let _e3960 = colour_4;
            let _e3961 = draw;
            colour_4 = (_e3960 * _e3961.up.w);
        }
    }
    let _e3965 = frame;
    let _e3970 = blend_1;
    let _e3973 = flags;
    let _e3979 = draw;
    if ((((_e3965.track_crowd_light.w > 0.5f) && (_e3970 == kOpaque)) && (_e3973 == 2049u)) && (abs((_e3979.params.w - 1f)) < 0.001f)) {
        {
            let _e3990 = n_14;
            let _e3991 = up_10;
            crowd_u = clamp((0.5f + (0.5f * dot(_e3990, _e3991))), 0f, 1f);
            let _e3999 = frame;
            c_dark = clamp(_e3999.track_crowd_dark.xyz, vec3(0.2f), vec3(1.5f));
            let _e4008 = frame;
            c_light = clamp(_e4008.track_crowd_light.xyz, vec3(0.5f), vec3(2f));
            let _e4025 = crowd_u;
            c_def = mix(vec3<f32>(0.501f, 0.521f, 0.541f), vec3<f32>(1.5f, 1.5f, 1.5f), vec3(_e4025));
            let _e4029 = colour_4;
            let _e4030 = c_dark;
            let _e4031 = c_light;
            let _e4032 = crowd_u;
            let _e4035 = c_def;
            colour_4 = (_e4029 * clamp((mix(_e4030, _e4031, vec3(_e4032)) / max(_e4035, vec3(0.1f))), vec3(0.55f), vec3(1.55f)));
        }
    }
    let _e4046 = colour_4;
    let _e4047 = eye_dist;
    let _e4048 = view;
    let _e4050 = up_10;
    let _e4051 = sun_8;
    let _e4052 = apply_haze_dir(_e4046, _e4047, -(_e4048), _e4050, _e4051);
    colour_4 = _e4052;
    let _e4055 = colour_4;
    let _e4056 = out_rgb(_e4055);
    encoded = _e4056;
    let _e4058 = blend_1;
    if (_e4058 == kAlpha) {
        {
            let _e4060 = encoded;
            let _e4061 = alpha;
            let _e4062 = (_e4060 * _e4061);
            let _e4063 = alpha;
            out_color = vec4<f32>(_e4062.x, _e4062.y, _e4062.z, _e4063);
            return;
        }
    } else {
        let _e4068 = blend_1;
        if ((_e4068 == kOpaque) && kLinearOut) {
            {
                let _e4071 = encoded;
                let _e4072 = surf_gloss;
                out_color = vec4<f32>(_e4071.x, _e4071.y, _e4071.z, _e4072);
                return;
            }
        } else {
            {
                let _e4077 = encoded;
                let _e4078 = alpha;
                out_color = vec4<f32>(_e4077.x, _e4077.y, _e4077.z, _e4078);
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
