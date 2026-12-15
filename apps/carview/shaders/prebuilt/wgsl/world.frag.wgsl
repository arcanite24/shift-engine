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
    let _e132 = uv_1;
    let _e133 = textureSample(light_map_tex, light_map_smp, _e132);
    return _e133;
}

fn dither_threshold() -> f32 {
    var k: vec2<f32> = vec2<f32>(0.06711056f, 0.00583715f);

    let _e186 = gl_FragCoord_1;
    let _e188 = k;
    return fract((52.982918f * fract(dot(_e186.xy, _e188))));
}

fn sky_hash(p: vec2<f32>) -> f32 {
    var p_1: vec2<f32>;
    var q: vec3<f32>;

    p_1 = p;
    let _e191 = p_1;
    q = fract((vec3<f32>(_e191.xyx) * 0.1031f));
    let _e198 = q;
    let _e199 = q;
    let _e200 = q;
    q = (_e198 + vec3(dot(_e199, (_e200.yzx + vec3(33.33f)))));
    let _e208 = q;
    let _e210 = q;
    let _e213 = q;
    return fract(((_e208.x + _e210.y) * _e213.z));
}

fn sky_noise(p_2: vec2<f32>) -> f32 {
    var p_3: vec2<f32>;
    var i: vec2<f32>;
    var f: vec2<f32>;

    p_3 = p_2;
    let _e191 = p_3;
    i = floor(_e191);
    let _e194 = p_3;
    f = fract(_e194);
    let _e197 = f;
    let _e198 = f;
    let _e202 = f;
    f = ((_e197 * _e198) * (vec2(3f) - (2f * _e202)));
    let _e207 = i;
    let _e208 = sky_hash(_e207);
    let _e209 = i;
    let _e216 = sky_hash((_e209 + vec2<f32>(1f, 0f)));
    let _e217 = f;
    let _e220 = i;
    let _e227 = sky_hash((_e220 + vec2<f32>(0f, 1f)));
    let _e228 = i;
    let _e235 = sky_hash((_e228 + vec2<f32>(1f, 1f)));
    let _e236 = f;
    let _e239 = f;
    return mix(mix(_e208, _e216, _e217.x), mix(_e227, _e235, _e236.x), _e239.y);
}

fn sky_fbm(p_4: vec2<f32>) -> f32 {
    var p_5: vec2<f32>;
    var v: f32 = 0f;
    var a: f32 = 0.5f;
    var i_1: i32 = 0i;

    p_5 = p_4;
    loop {
        let _e197 = i_1;
        if !((_e197 < 5i)) {
            break;
        }
        {
            let _e204 = v;
            let _e205 = a;
            let _e206 = p_5;
            let _e207 = sky_noise(_e206);
            v = (_e204 + (_e205 * _e207));
            let _e210 = p_5;
            p_5 = ((_e210 * 2.03f) + vec2<f32>(17.1f, 9.2f));
            let _e217 = a;
            a = (_e217 * 0.5f);
        }
        continuing {
            let _e201 = i_1;
            i_1 = (_e201 + 1i);
        }
    }
    let _e220 = v;
    return _e220;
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
    let _e195 = dir_1;
    let _e196 = up_1;
    h = dot(_e195, _e196);
    let _e199 = h;
    hc = clamp(_e199, 0f, 1f);
    let _e204 = dir_1;
    let _e205 = sun_1;
    toward = max(dot(_e204, _e205), 0f);
    let _e210 = frame;
    if (_e210.sun_color.w >= 0f) {
        {
            let _e215 = sun_1;
            let _e216 = up_1;
            sun_elev = dot(_e215, _e216);
            let _e222 = sun_elev;
            day_vis = smoothstep(-0.08f, 0.16f, _e222);
            let _e225 = frame;
            night_amt = clamp(_e225.sky_color.w, 0f, 1f);
            let _e232 = frame;
            let _e237 = frame;
            let _e242 = night_amt;
            tod_horizon = mix((_e232.fog_color.xyz * 1.45f), (_e237.sky_color.xyz * 0.72f), vec3((_e242 * 0.55f)));
            let _e248 = frame;
            let _e253 = night_amt;
            tod_zenith = (_e248.sky_color.xyz * mix(1.25f, 0.45f, _e253));
            let _e257 = tod_horizon;
            let _e258 = tod_zenith;
            let _e259 = hc;
            sky = mix(_e257, _e258, vec3(pow(_e259, 0.55f)));
            let _e265 = sky;
            let _e266 = frame;
            let _e269 = toward;
            let _e273 = hc;
            let _e278 = day_vis;
            sky = mix(_e265, _e266.fog_scatter.xyz, vec3((((pow(_e269, 6f) * (1f - _e273)) * 0.55f) * _e278)));
            let _e282 = sky;
            let _e283 = frame;
            let _e286 = toward;
            let _e291 = toward;
            let _e298 = day_vis;
            sky = (_e282 + ((_e283.sun_color.xyz * ((pow(_e286, 64f) * 0.55f) + (pow(_e291, 900f) * 5f))) * _e298));
            let _e301 = h;
            if (_e301 > 0.02f) {
                {
                    let _e304 = up_1;
                    if (abs(_e304.y) < 0.9f) {
                        let _e309 = up_1;
                        local = cross(_e309, vec3<f32>(0f, 1f, 0f));
                    } else {
                        let _e318 = up_1;
                        local = cross(_e318, vec3<f32>(1f, 0f, 0f));
                    }
                    let _e328 = local;
                    side = normalize(_e328);
                    let _e331 = side;
                    let _e332 = up_1;
                    fwd = cross(_e331, _e332);
                    let _e335 = dir_1;
                    let _e336 = side;
                    let _e338 = dir_1;
                    let _e339 = fwd;
                    let _e342 = h;
                    uv_2 = (vec2<f32>(dot(_e335, _e336), dot(_e338, _e339)) / vec2((_e342 + 0.08f)));
                    let _e348 = uv_2;
                    uv_2 = clamp(_e348, vec2(-40f), vec2(40f));
                    let _e355 = uv_2;
                    let _e358 = sky_fbm((_e355 * 1.6f));
                    c = _e358;
                    let _e362 = c;
                    let _e366 = h;
                    cover = (smoothstep(0.48f, 0.78f, _e362) * smoothstep(0.02f, 0.22f, _e366));
                    let _e370 = frame;
                    let _e375 = night_amt;
                    let _e378 = frame;
                    let _e382 = sun_elev;
                    let _e386 = day_vis;
                    cloud_lit = ((_e370.sky_color.xyz * mix(1.4f, 0.55f, _e375)) + (_e378.sun_color.xyz * ((0.65f * max(_e382, 0f)) * _e386)));
                    let _e391 = cloud_lit;
                    let _e394 = cloud_lit;
                    let _e399 = c;
                    cloud = mix((_e391 * 0.65f), (_e394 * 1.15f), vec3(smoothstep(0.5f, 0.9f, _e399)));
                    let _e404 = cloud;
                    let _e405 = frame;
                    let _e408 = toward;
                    let _e414 = day_vis;
                    cloud = (_e404 + (((_e405.sun_color.xyz * pow(_e408, 8f)) * 0.3f) * _e414));
                    let _e417 = sky;
                    let _e418 = cloud;
                    let _e419 = cover;
                    let _e422 = night_amt;
                    sky = mix(_e417, _e418, vec3((_e419 * mix(0.82f, 0.3f, _e422))));
                }
            }
            let _e427 = sky;
            let _e431 = h;
            if (_e431 < 0f) {
                local_1 = 0.65f;
            } else {
                local_1 = 1f;
            }
            let _e437 = local_1;
            return (max(_e427, vec3(0f)) * _e437);
        }
    }
    let _e439 = hc;
    sky_1 = mix(kSkyHorizon, kSkyZenith, vec3(pow(_e439, 0.55f)));
    let _e445 = sky_1;
    let _e450 = toward;
    let _e454 = hc;
    sky_1 = mix(_e445, vec3<f32>(0.8f, 0.7f, 0.55f), vec3(((pow(_e450, 6f) * (1f - _e454)) * 0.55f)));
    let _e461 = sky_1;
    let _e462 = toward;
    let _e467 = toward;
    sky_1 = (_e461 + (kSunColour * ((pow(_e462, 64f) * 0.6f) + (pow(_e467, 900f) * 6f))));
    let _e475 = h;
    if (_e475 > 0.02f) {
        {
            let _e478 = up_1;
            if (abs(_e478.y) < 0.9f) {
                let _e483 = up_1;
                local_2 = cross(_e483, vec3<f32>(0f, 1f, 0f));
            } else {
                let _e492 = up_1;
                local_2 = cross(_e492, vec3<f32>(1f, 0f, 0f));
            }
            let _e502 = local_2;
            side_1 = normalize(_e502);
            let _e505 = side_1;
            let _e506 = up_1;
            fwd_1 = cross(_e505, _e506);
            let _e509 = dir_1;
            let _e510 = side_1;
            let _e512 = dir_1;
            let _e513 = fwd_1;
            let _e516 = h;
            uv_3 = (vec2<f32>(dot(_e509, _e510), dot(_e512, _e513)) / vec2((_e516 + 0.08f)));
            let _e522 = uv_3;
            uv_3 = clamp(_e522, vec2(-40f), vec2(40f));
            let _e529 = uv_3;
            let _e532 = sky_fbm((_e529 * 1.6f));
            c_1 = _e532;
            let _e536 = c_1;
            let _e540 = h;
            cover_1 = (smoothstep(0.48f, 0.78f, _e536) * smoothstep(0.02f, 0.22f, _e540));
            let _e554 = c_1;
            cloud_1 = mix(vec3<f32>(0.62f, 0.65f, 0.7f), vec3<f32>(1.05f, 1f, 0.94f), vec3(smoothstep(0.5f, 0.9f, _e554)));
            let _e559 = cloud_1;
            let _e560 = toward;
            cloud_1 = (_e559 + ((kSunColour * pow(_e560, 8f)) * 0.35f));
            let _e567 = sky_1;
            let _e568 = cloud_1;
            let _e569 = cover_1;
            sky_1 = mix(_e567, _e568, vec3((_e569 * 0.85f)));
        }
    }
    let _e574 = sky_1;
    let _e575 = h;
    if (_e575 < 0f) {
        local_3 = 0.85f;
    } else {
        local_3 = 1f;
    }
    let _e581 = local_3;
    return (_e574 * _e581);
}

fn sky_grade(c_2: vec3<f32>) -> vec3<f32> {
    var c_3: vec3<f32>;
    var local_4: vec3<f32>;

    c_3 = c_2;
    if kLinearOut {
        let _e201 = c_3;
        local_4 = (_e201 / kPostGrade);
    } else {
        let _e203 = c_3;
        local_4 = _e203;
    }
    let _e205 = local_4;
    return _e205;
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
    let _e205 = dir_3;
    let _e206 = up_3;
    hc_1 = clamp(dot(_e205, _e206), 0f, 1f);
    let _e212 = hc_1;
    c_4 = mix(kSkyHorizon, kSkyZenith, vec3(pow(_e212, 0.55f)));
    let _e218 = dir_3;
    let _e219 = sun_3;
    toward_1 = max(dot(_e218, _e219), 0f);
    let _e224 = c_4;
    let _e229 = toward_1;
    let _e233 = hc_1;
    let _e240 = sky_grade(mix(_e224, vec3<f32>(0.8f, 0.7f, 0.55f), vec3(((pow(_e229, 6f) * (1f - _e233)) * 0.55f))));
    return _e240;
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
    let _e203 = position_1;
    let _e204 = frame;
    to = (_e203 - _e204.eye.xyz);
    let _e209 = to;
    d = length(_e209);
    let _e212 = frame;
    if (_e212.sun_color.w >= 0f) {
        {
            let _e217 = frame;
            fog_start = _e217.fog_color.w;
            let _e221 = frame;
            fog_dens = max(_e221.fog_params.x, 0f);
            let _e227 = d;
            let _e228 = fog_start;
            let _e233 = fog_dens;
            t_dist = exp2((-(max((_e227 - _e228), 0f)) * _e233));
            let _e238 = t_dist;
            fog_dist = (1f - _e238);
            let _e241 = to;
            let _e242 = up_5;
            let _e245 = frame;
            world_y = (dot(_e241, vec3<f32>(_e242)) + _e245.car_light_bot.w);
            let _e250 = frame;
            let _e253 = frame;
            h_span = max((_e250.fog_params.z - _e253.fog_params.y), 1f);
            let _e260 = world_y;
            let _e261 = frame;
            let _e265 = h_span;
            h_u = clamp(((_e260 - _e261.fog_params.y) / _e265), 0f, 1f);
            let _e271 = h_u;
            let _e272 = h_u;
            let _e276 = h_u;
            h_smooth = ((_e271 * _e272) * (3f - (2f * _e276)));
            let _e281 = fog_dist;
            let _e283 = h_smooth;
            let _e284 = frame;
            fog_amt = clamp((_e281 * (1f - (_e283 * _e284.fog_params.w))), 0f, 1f);
            let _e295 = fog_amt;
            return (1f - _e295);
        }
    }
    let _e298 = d;
    f_1 = (kFogMax * (1f - exp((-(max((_e298 - kFogNear), 0f)) / 1786f))));
    let _e314 = f_1;
    return (1f - _e314);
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
    let _e209 = frame;
    if (_e209.sun_color.w >= 0f) {
        {
            let _e214 = frame;
            fog_start_1 = _e214.fog_color.w;
            let _e218 = frame;
            fog_dens_1 = max(_e218.fog_params.x, 0f);
            let _e224 = d_2;
            let _e225 = fog_start_1;
            let _e230 = fog_dens_1;
            t_dist_1 = exp2((-(max((_e224 - _e225), 0f)) * _e230));
            let _e235 = t_dist_1;
            fog_dist_1 = (1f - _e235);
            let _e238 = d_2;
            let _e239 = view_dir_1;
            let _e240 = up_7;
            let _e243 = frame;
            world_y_1 = ((_e238 * dot(_e239, _e240)) + _e243.car_light_bot.w);
            let _e248 = frame;
            let _e251 = frame;
            h_span_1 = max((_e248.fog_params.z - _e251.fog_params.y), 1f);
            let _e258 = world_y_1;
            let _e259 = frame;
            let _e263 = h_span_1;
            h_u_1 = clamp(((_e258 - _e259.fog_params.y) / _e263), 0f, 1f);
            let _e269 = h_u_1;
            let _e270 = h_u_1;
            let _e274 = h_u_1;
            h_smooth_1 = ((_e269 * _e270) * (3f - (2f * _e274)));
            let _e282 = up_7;
            let _e283 = sun_5;
            let _e287 = frame;
            day_haze = (smoothstep(-0.02f, 0.16f, dot(_e282, _e283)) * (1f - clamp(_e287.sky_color.w, 0f, 1f)));
            let _e296 = fog_dist_1;
            let _e299 = day_haze;
            min_aerial = clamp(((_e296 * 0.3f) * _e299), 0f, 0.42f);
            let _e305 = fog_dist_1;
            let _e307 = h_smooth_1;
            let _e308 = frame;
            let _e314 = min_aerial;
            fog_amt_1 = clamp(max((_e305 * (1f - (_e307 * _e308.fog_params.w))), _e314), 0f, 1f);
            let _e320 = d_2;
            sc_dist = clamp((_e320 / 10000f), 0f, 1f);
            let _e327 = frame;
            fog_col = _e327.fog_color.xyz;
            let _e332 = fog_amt_1;
            let _e335 = sc_dist;
            if (!(kMobileFast) || ((_e332 > 0.02f) && (_e335 > 0.02f))) {
                {
                    let _e340 = view_dir_1;
                    let _e341 = sun_5;
                    let _e346 = frame;
                    sc_ang = pow(clamp(dot(_e340, _e341), 0f, 1f), max(_e346.fog_scatter.w, 1f));
                    let _e353 = fog_col;
                    let _e354 = frame;
                    let _e357 = sc_dist;
                    let _e358 = sc_ang;
                    fog_col = mix(_e353, _e354.fog_scatter.xyz, vec3((_e357 * _e358)));
                }
            }
            let _e362 = colour_1;
            let _e364 = fog_amt_1;
            let _e367 = fog_amt_1;
            let _e368 = fog_col;
            return ((_e362 * (1f - _e364)) + (_e367 * _e368));
        }
    }
    let _e372 = d_2;
    f_2 = (kFogMax * (1f - exp((-(max((_e372 - kFogNear), 0f)) / 1786f))));
    let _e387 = colour_1;
    let _e388 = view_dir_1;
    let _e389 = up_7;
    let _e390 = sun_5;
    let _e391 = haze_colour(_e388, _e389, _e390);
    let _e392 = f_2;
    return mix(_e387, _e391, vec3(_e392));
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
    let _e207 = position_3;
    let _e208 = frame;
    to_1 = (_e207 - _e208.eye.xyz);
    let _e213 = to_1;
    d_3 = length(_e213);
    let _e216 = to_1;
    let _e217 = d_3;
    view_dir_2 = vec3<f32>((_e216 / vec3(max(_e217, 0.001f))));
    let _e224 = colour_3;
    let _e225 = d_3;
    let _e226 = view_dir_2;
    let _e227 = up_9;
    let _e228 = sun_7;
    let _e229 = apply_haze_dir(_e224, _e225, _e226, _e227, _e228);
    return _e229;
}

fn encode_srgb(c_5: vec3<f32>) -> vec3<f32> {
    var c_6: vec3<f32>;

    c_6 = c_5;
    let _e201 = c_6;
    c_6 = max(_e201, vec3(0f));
    let _e205 = c_6;
    let _e209 = c_6;
    let _e221 = c_6;
    return mix((_e205 * 12.92f), ((1.055f * pow(_e209, vec3(0.41666666f))) - vec3(0.055f)), step(vec3(0.0031308f), _e221));
}

fn sanitize_hdr(c_7: vec3<f32>, hi: f32) -> vec3<f32> {
    var c_8: vec3<f32>;
    var hi_1: f32;

    c_8 = c_7;
    hi_1 = hi;
    let _e205 = c_8;
    let _e206 = c_8;
    c_8 = select(vec3(0f), _e205, (_e206 >= vec3(0f)));
    let _e213 = c_8;
    let _e214 = hi_1;
    let _e217 = c_8;
    return select(vec3(0f), min(_e213, vec3(_e214)), (_e217 < vec3(32768f)));
}

fn safe_half_vec(a_1: vec3<f32>, b: vec3<f32>) -> vec3<f32> {
    var a_2: vec3<f32>;
    var b_1: vec3<f32>;
    var s: vec3<f32>;
    var l2_: f32;
    var local_5: vec3<f32>;

    a_2 = a_1;
    b_1 = b;
    let _e203 = a_2;
    let _e204 = b_1;
    s = (_e203 + _e204);
    let _e207 = s;
    let _e208 = s;
    l2_ = dot(_e207, _e208);
    let _e211 = l2_;
    if (_e211 > 0.00001f) {
        let _e214 = s;
        let _e215 = l2_;
        local_5 = (_e214 * inverseSqrt(_e215));
    } else {
        local_5 = vec3(0f);
    }
    let _e221 = local_5;
    return _e221;
}

fn safe_spec_pow(x: f32, e: f32) -> f32 {
    var x_1: f32;
    var e_1: f32;
    var xc: f32;
    var local_6: f32;

    x_1 = x;
    e_1 = e;
    let _e203 = x_1;
    xc = clamp(_e203, 0f, 1f);
    let _e208 = xc;
    if (_e208 > 0.0001f) {
        let _e211 = xc;
        let _e212 = e_1;
        local_6 = pow(_e211, _e212);
    } else {
        local_6 = 0f;
    }
    let _e216 = local_6;
    return _e216;
}

fn safe_spec_pow_hp(x_2: f32, e_2: f32) -> f32 {
    var x_3: f32;
    var e_3: f32;
    var xc_1: f32;
    var local_7: f32;

    x_3 = x_2;
    e_3 = e_2;
    let _e203 = x_3;
    xc_1 = clamp(_e203, 0f, 1f);
    let _e208 = xc_1;
    if (_e208 > 0.0001f) {
        let _e211 = xc_1;
        let _e212 = e_3;
        local_7 = pow(_e211, _e212);
    } else {
        local_7 = 0f;
    }
    let _e216 = local_7;
    return _e216;
}

fn out_rgb(c_9: vec3<f32>) -> vec3<f32> {
    var c_10: vec3<f32>;
    var local_8: vec3<f32>;

    c_10 = c_9;
    if kLinearOut {
        let _e201 = c_10;
        let _e203 = sanitize_hdr(_e201, 64f);
        local_8 = _e203;
    } else {
        let _e204 = c_10;
        let _e206 = sanitize_hdr(_e204, 64f);
        let _e207 = encode_srgb(_e206);
        local_8 = _e207;
    }
    let _e209 = local_8;
    return _e209;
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
    let _e205 = s_2;
    uv_4 = ((_e205.xy * 0.5f) + vec2(0.5f));
    let _e213 = is_far_1;
    let _e217 = frame;
    if ((!(_e213) || !(kMobileFast)) && (_e217.shadow.w > 1.5f)) {
        {
            if kMobileFast {
                local_10 = 0.95f;
            } else {
                let _e224 = is_far_1;
                if _e224 {
                    local_9 = 1.25f;
                } else {
                    local_9 = 1.65f;
                }
                let _e228 = local_9;
                local_10 = _e228;
            }
            let _e230 = local_10;
            pcf_r = _e230;
            let _e232 = frame;
            let _e235 = pcf_r;
            t = (_e232.shadow.y * _e235);
            let _e238 = uv_4;
            let _e239 = t;
            let _e243 = t;
            uv0_ = clamp((_e238 + vec2<f32>(-(_e239), (-0.5f * _e243))), vec2(0.0005f), vec2(0.9995f));
            let _e253 = uv_4;
            let _e255 = t;
            let _e257 = t;
            uv1_ = clamp((_e253 + vec2<f32>((0.5f * _e255), -(_e257))), vec2(0.0005f), vec2(0.9995f));
            let _e267 = uv_4;
            let _e268 = t;
            let _e270 = t;
            uv2_ = clamp((_e267 + vec2<f32>(_e268, (0.5f * _e270))), vec2(0.0005f), vec2(0.9995f));
            let _e280 = uv_4;
            let _e283 = t;
            let _e285 = t;
            uv3_ = clamp((_e280 + vec2<f32>((-0.5f * _e283), _e285)), vec2(0.0005f), vec2(0.9995f));
            let _e294 = uv0_;
            let _e295 = layer_1;
            let _e296 = s_2;
            let _e300 = vec4<f32>(_e294.x, _e294.y, _e295, _e296.z);
            let _e305 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e300.xy, i32(_e300.z), _e300.w);
            acc = _e305;
            let _e307 = acc;
            let _e308 = uv1_;
            let _e309 = layer_1;
            let _e310 = s_2;
            let _e314 = vec4<f32>(_e308.x, _e308.y, _e309, _e310.z);
            let _e319 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e314.xy, i32(_e314.z), _e314.w);
            acc = (_e307 + _e319);
            let _e321 = acc;
            let _e322 = uv2_;
            let _e323 = layer_1;
            let _e324 = s_2;
            let _e328 = vec4<f32>(_e322.x, _e322.y, _e323, _e324.z);
            let _e333 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e328.xy, i32(_e328.z), _e328.w);
            acc = (_e321 + _e333);
            let _e335 = acc;
            let _e336 = uv3_;
            let _e337 = layer_1;
            let _e338 = s_2;
            let _e342 = vec4<f32>(_e336.x, _e336.y, _e337, _e338.z);
            let _e347 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e342.xy, i32(_e342.z), _e342.w);
            acc = (_e335 + _e347);
            let _e349 = acc;
            return (_e349 * 0.25f);
        }
    }
    let _e352 = uv_4;
    uvc = clamp(_e352, vec2(0.0005f), vec2(0.9995f));
    let _e359 = uvc;
    let _e360 = layer_1;
    let _e361 = s_2;
    let _e365 = vec4<f32>(_e359.x, _e359.y, _e360, _e361.z);
    let _e370 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e365.xy, i32(_e365.z), _e365.w);
    return _e370;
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
    let _e211 = pcss_mode_1;
    if ((!(kEnablePcss) || kMobileFast) || (_e211 < 0.5f)) {
        let _e215 = s_4;
        let _e216 = layer_3;
        let _e217 = is_far_3;
        let _e218 = sample_cascade_pcf(_e215, _e216, _e217);
        return _e218;
    }
    let _e219 = s_4;
    uv_5 = ((_e219.xy * 0.5f) + vec2(0.5f));
    let _e227 = frame;
    texel = _e227.shadow.y;
    let _e231 = frame;
    if (_e231.phase_b_params.z > 0.0001f) {
        let _e237 = dither_threshold();
        let _e238 = frame;
        local_11 = (6.2831855f * fract((_e237 + (_e238.phase_b_params.z * 0.618034f))));
    } else {
        local_11 = 0.7853982f;
    }
    let _e248 = local_11;
    ang = _e248;
    let _e250 = pcss_mode_1;
    if (_e250 > 1.5f) {
        local_12 = 6.5f;
    } else {
        local_12 = 5f;
    }
    let _e256 = local_12;
    let _e257 = cascade_scale_1;
    search_r = (_e256 * _e257);
    let _e260 = texel;
    let _e261 = search_r;
    search_uv = (_e260 * _e261);
    let _e268 = uv_5;
    uvc_1 = clamp(_e268, vec2(0.0005f), vec2(0.9995f));
    let _e275 = uvc_1;
    let _e276 = layer_3;
    let _e279 = vec3<f32>(_e275.x, _e275.y, _e276);
    let _e283 = textureSample(shadow_depth_raw_tex, shadow_depth_raw_smp, _e279.xy, i32(_e279.z));
    d_center = _e283.x;
    let _e286 = d_center;
    let _e287 = s_4;
    if (_e286 < (_e287.z - 0.0002f)) {
        {
            let _e292 = blocker_sum;
            let _e293 = d_center;
            blocker_sum = (_e292 + _e293);
            let _e295 = blockers;
            blockers = (_e295 + 1i);
        }
    }
    loop {
        let _e300 = i_2;
        if !((_e300 < 8i)) {
            break;
        }
        {
            let _e307 = i_2;
            r = sqrt(((f32(_e307) + 0.5f) * 0.125f));
            let _e315 = i_2;
            let _e319 = ang;
            th = ((f32(_e315) * 2.3999631f) + _e319);
            let _e322 = th;
            let _e324 = th;
            let _e327 = r;
            let _e328 = search_uv;
            o = (vec2<f32>(cos(_e322), sin(_e324)) * (_e327 * _e328));
            let _e332 = uv_5;
            let _e333 = o;
            suv = clamp((_e332 + _e333), vec2(0.0005f), vec2(0.9995f));
            let _e341 = suv;
            let _e342 = layer_3;
            let _e345 = vec3<f32>(_e341.x, _e341.y, _e342);
            let _e349 = textureSample(shadow_depth_raw_tex, shadow_depth_raw_smp, _e345.xy, i32(_e345.z));
            d_4 = _e349.x;
            let _e352 = d_4;
            let _e353 = s_4;
            if (_e352 < (_e353.z - 0.00025f)) {
                {
                    let _e358 = blocker_sum;
                    let _e359 = d_4;
                    blocker_sum = (_e358 + _e359);
                    let _e361 = blockers;
                    blockers = (_e361 + 1i);
                }
            }
        }
        continuing {
            let _e304 = i_2;
            i_2 = (_e304 + 1i);
        }
    }
    let _e364 = blockers;
    if (_e364 == 0i) {
        {
            let _e367 = uvc_1;
            let _e368 = layer_3;
            let _e369 = s_4;
            let _e373 = vec4<f32>(_e367.x, _e367.y, _e368, _e369.z);
            let _e378 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e373.xy, i32(_e373.z), _e373.w);
            return _e378;
        }
    }
    let _e379 = blocker_sum;
    let _e380 = blockers;
    avg_blocker = (_e379 / f32(_e380));
    let _e387 = frame.shadow_matrix[0];
    let _e392 = frame.shadow_matrix[1];
    let _e397 = frame.shadow_matrix[2];
    inv_depth_span = length(vec3<f32>(_e387.z, _e392.z, _e397.z));
    let _e402 = inv_depth_span;
    if (_e402 > 0.000001f) {
        let _e406 = inv_depth_span;
        local_13 = (1f / _e406);
    } else {
        local_13 = 720f;
    }
    let _e410 = local_13;
    depth_span_m = _e410;
    let _e412 = s_4;
    let _e414 = avg_blocker;
    let _e418 = depth_span_m;
    blocker_dist_m = (max((_e412.z - _e414), 0f) * _e418);
    let _e421 = pcss_mode_1;
    if (_e421 > 1.5f) {
        local_14 = 8.5f;
    } else {
        local_14 = 6f;
    }
    let _e427 = local_14;
    max_r = _e427;
    let _e429 = blocker_dist_m;
    let _e432 = cascade_scale_1;
    let _e435 = max_r;
    penumbra = clamp(((_e429 * 0.62f) * _e432), 0.85f, _e435);
    let _e438 = texel;
    let _e439 = penumbra;
    filter_uv = (_e438 * _e439);
    let _e442 = pcss_mode_1;
    if (_e442 > 1.5f) {
        local_15 = 16i;
    } else {
        local_15 = 12i;
    }
    let _e448 = local_15;
    taps = _e448;
    let _e451 = taps;
    inv_taps = (1f / f32(_e451));
    loop {
        let _e459 = i_3;
        let _e460 = taps;
        if !((_e459 < _e460)) {
            break;
        }
        {
            let _e466 = i_3;
            let _e470 = inv_taps;
            r_1 = sqrt(((f32(_e466) + 0.5f) * _e470));
            let _e474 = i_3;
            let _e478 = ang;
            th_1 = ((f32(_e474) * 2.3999631f) + _e478);
            let _e481 = th_1;
            let _e483 = th_1;
            let _e486 = r_1;
            let _e487 = filter_uv;
            o_1 = (vec2<f32>(cos(_e481), sin(_e483)) * (_e486 * _e487));
            let _e491 = uv_5;
            let _e492 = o_1;
            suv_1 = clamp((_e491 + _e492), vec2(0.0005f), vec2(0.9995f));
            let _e500 = lit;
            let _e501 = suv_1;
            let _e502 = layer_3;
            let _e503 = s_4;
            let _e507 = vec4<f32>(_e501.x, _e501.y, _e502, _e503.z);
            let _e512 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e507.xy, i32(_e507.z), _e507.w);
            lit = (_e500 + _e512);
        }
        continuing {
            let _e463 = i_3;
            i_3 = (_e463 + 1i);
        }
    }
    let _e514 = lit;
    let _e515 = inv_taps;
    return (_e514 * _e515);
}

fn decode_shadow_color() -> vec3<f32> {
    var bits: u32;

    let _e199 = frame;
    bits = bitcast<u32>(_e199.shadow_bias.w);
    let _e204 = bits;
    if ((_e204 >> 24u) != 63u) {
        return vec3(1f);
    }
    let _e211 = bits;
    let _e215 = bits;
    let _e221 = bits;
    return (vec3<f32>(f32((_e211 & 255u)), f32(((_e215 >> 8u) & 255u)), f32(((_e221 >> 16u) & 255u))) * 0.003921569f);
}

fn shadow_ambient_tint(occluded: f32) -> vec3<f32> {
    var occluded_1: f32;
    var sc: vec3<f32>;
    var luma: f32;
    var local_16: vec3<f32>;
    var chroma: vec3<f32>;
    var depth: f32;

    occluded_1 = occluded;
    let _e201 = occluded_1;
    if (_e201 <= 0.001f) {
        return vec3(1f);
    }
    let _e206 = decode_shadow_color();
    sc = _e206;
    let _e208 = sc;
    luma = dot(_e208, vec3<f32>(0.2126f, 0.7152f, 0.0722f));
    let _e215 = luma;
    if (_e215 > 0.01f) {
        let _e218 = sc;
        let _e219 = luma;
        local_16 = clamp((_e218 / vec3(_e219)), vec3(0.65f), vec3(1.35f));
    } else {
        local_16 = vec3(1f);
    }
    let _e230 = local_16;
    chroma = _e230;
    let _e234 = luma;
    depth = mix(0.88f, 1f, clamp(_e234, 0f, 1f));
    let _e242 = chroma;
    let _e243 = depth;
    let _e245 = occluded_1;
    return mix(vec3(1f), (_e242 * _e243), vec3(clamp(_e245, 0f, 1f)));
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
    let _e221 = frame;
    if (_e221.shadow.x < 0.5f) {
        return false;
    }
    let _e227 = frame;
    three_c = (kThreeCascades && (_e227.shadow_mid_bias.y > 0.5f));
    let _e234 = n_1;
    nh = vec3<f32>(_e234);
    let _e237 = frame;
    let _e239 = p_7;
    let _e240 = nh;
    let _e241 = frame;
    let _e245 = (_e239 + (_e240 * _e241.shadow_bias.x));
    sn = (_e237.shadow_matrix * vec4<f32>(_e245.x, _e245.y, _e245.z, 1f));
    let _e253 = sn;
    let _e256 = sn;
    edge_n = max(abs(_e253.x), abs(_e256.y));
    let _e261 = edge_n;
    let _e264 = sn;
    let _e269 = sn;
    near_ok = (((_e261 < 1f) && (_e264.z > 0f)) && (_e269.z < 1f));
    let _e275 = three_c;
    if _e275 {
        {
            let _e276 = near_ok;
            if _e276 {
                {
                    let _e277 = sn;
                    (*out_sc) = _e277;
                    let _e278 = edge_n;
                    if (_e278 >= 0.8f) {
                        {
                            let _e281 = frame;
                            let _e283 = p_7;
                            let _e284 = nh;
                            let _e285 = frame;
                            let _e289 = (_e283 + (_e284 * _e285.shadow_mid_bias.x));
                            sm = (_e281.shadow_matrix_mid * vec4<f32>(_e289.x, _e289.y, _e289.z, 1f));
                            let _e297 = sm;
                            let _e300 = sm;
                            edge_m = max(abs(_e297.x), abs(_e300.y));
                            let _e305 = edge_m;
                            let _e308 = sm;
                            let _e313 = sm;
                            if (((_e305 < 1f) && (_e308.z > 0f)) && (_e313.z < 1f)) {
                                {
                                    let _e318 = sm;
                                    (*out_sc2_) = _e318;
                                    (*out_layer2_) = 1f;
                                    let _e322 = edge_n;
                                    (*out_blend) = smoothstep(0.8f, 0.98f, _e322);
                                }
                            }
                        }
                    }
                    return true;
                }
            }
            let _e325 = frame;
            let _e327 = p_7;
            let _e328 = nh;
            let _e329 = frame;
            let _e333 = (_e327 + (_e328 * _e329.shadow_mid_bias.x));
            sm_1 = (_e325.shadow_matrix_mid * vec4<f32>(_e333.x, _e333.y, _e333.z, 1f));
            let _e341 = sm_1;
            let _e344 = sm_1;
            edge_m_1 = max(abs(_e341.x), abs(_e344.y));
            let _e349 = edge_m_1;
            let _e352 = sm_1;
            let _e357 = sm_1;
            mid_ok = (((_e349 < 1f) && (_e352.z > 0f)) && (_e357.z < 1f));
            let _e363 = mid_ok;
            if _e363 {
                {
                    let _e364 = sm_1;
                    (*out_sc) = _e364;
                    (*out_layer) = 1f;
                    (*out_c_scale) = 0.35f;
                    let _e367 = edge_m_1;
                    if (_e367 >= 0.8f) {
                        {
                            let _e370 = frame;
                            let _e372 = p_7;
                            let _e373 = nh;
                            let _e374 = frame;
                            let _e378 = (_e372 + (_e373 * _e374.shadow_far_bias.x));
                            sf = (_e370.shadow_matrix_far * vec4<f32>(_e378.x, _e378.y, _e378.z, 1f));
                            let _e386 = sf;
                            let _e389 = sf;
                            edge_f = max(abs(_e386.x), abs(_e389.y));
                            let _e394 = edge_f;
                            let _e397 = sf;
                            let _e402 = sf;
                            if (((_e394 < 1f) && (_e397.z > 0f)) && (_e402.z < 1f)) {
                                {
                                    let _e407 = sf;
                                    (*out_sc2_) = _e407;
                                    (*out_layer2_) = 2f;
                                    let _e411 = edge_m_1;
                                    (*out_blend) = smoothstep(0.8f, 0.98f, _e411);
                                }
                            }
                        }
                    }
                    return true;
                }
            }
            let _e414 = frame;
            let _e416 = p_7;
            let _e417 = nh;
            let _e418 = frame;
            let _e422 = (_e416 + (_e417 * _e418.shadow_far_bias.x));
            sf_1 = (_e414.shadow_matrix_far * vec4<f32>(_e422.x, _e422.y, _e422.z, 1f));
            let _e430 = sf_1;
            let _e433 = sf_1;
            edge_f_1 = max(abs(_e430.x), abs(_e433.y));
            let _e438 = edge_f_1;
            let _e441 = sf_1;
            let _e446 = sf_1;
            if (((_e438 < 1f) && (_e441.z > 0f)) && (_e446.z < 1f)) {
                {
                    let _e451 = sf_1;
                    (*out_sc) = _e451;
                    (*out_layer) = 2f;
                    let _e455 = edge_f_1;
                    (*out_fade) = smoothstep(0.88f, 1f, _e455);
                    (*out_use_pcss) = false;
                    return true;
                }
            }
            return false;
        }
    }
    let _e460 = frame;
    if (_e460.shadow_far_bias.y > 0.5f) {
        {
            let _e465 = near_ok;
            if _e465 {
                {
                    let _e466 = sn;
                    (*out_sc) = _e466;
                    let _e467 = edge_n;
                    if (_e467 >= 0.78f) {
                        {
                            let _e470 = frame;
                            let _e472 = p_7;
                            let _e473 = nh;
                            let _e474 = frame;
                            let _e478 = (_e472 + (_e473 * _e474.shadow_far_bias.x));
                            sf_2 = (_e470.shadow_matrix_far * vec4<f32>(_e478.x, _e478.y, _e478.z, 1f));
                            let _e486 = sf_2;
                            let _e489 = sf_2;
                            edge_f_2 = max(abs(_e486.x), abs(_e489.y));
                            let _e494 = edge_f_2;
                            let _e497 = sf_2;
                            let _e502 = sf_2;
                            if (((_e494 < 1f) && (_e497.z > 0f)) && (_e502.z < 1f)) {
                                {
                                    let _e507 = sf_2;
                                    (*out_sc2_) = _e507;
                                    (*out_layer2_) = 1f;
                                    let _e511 = edge_n;
                                    (*out_blend) = smoothstep(0.78f, 0.98f, _e511);
                                }
                            }
                        }
                    }
                    return true;
                }
            }
            let _e514 = frame;
            let _e516 = p_7;
            let _e517 = nh;
            let _e518 = frame;
            let _e522 = (_e516 + (_e517 * _e518.shadow_far_bias.x));
            sf_3 = (_e514.shadow_matrix_far * vec4<f32>(_e522.x, _e522.y, _e522.z, 1f));
            let _e530 = sf_3;
            let _e533 = sf_3;
            edge_f_3 = max(abs(_e530.x), abs(_e533.y));
            let _e538 = edge_f_3;
            let _e541 = sf_3;
            let _e546 = sf_3;
            if (((_e538 < 1f) && (_e541.z > 0f)) && (_e546.z < 1f)) {
                {
                    let _e551 = sf_3;
                    (*out_sc) = _e551;
                    (*out_layer) = 1f;
                    let _e555 = edge_f_3;
                    (*out_fade) = smoothstep(0.88f, 1f, _e555);
                    (*out_use_pcss) = false;
                    return true;
                }
            }
            return false;
        }
    }
    let _e560 = near_ok;
    if !(_e560) {
        return false;
    }
    let _e563 = sn;
    (*out_sc) = _e563;
    let _e566 = edge_n;
    (*out_fade) = smoothstep(0.8f, 1f, _e566);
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
    let _e203 = frame;
    if (_e203.shadow.x < 0.5f) {
        return 1f;
    }
    let _e209 = n_3;
    nh_1 = vec3<f32>(_e209);
    let _e212 = frame;
    let _e214 = p_9;
    let _e215 = nh_1;
    let _e216 = frame;
    let _e220 = (_e214 + (_e215 * _e216.shadow_bias.x));
    sn_1 = (_e212.shadow_matrix * vec4<f32>(_e220.x, _e220.y, _e220.z, 1f));
    let _e228 = sn_1;
    let _e231 = sn_1;
    edge_n_1 = max(abs(_e228.x), abs(_e231.y));
    let _e236 = edge_n_1;
    let _e239 = sn_1;
    let _e244 = sn_1;
    if (((_e236 < 1f) && (_e239.z > 0f)) && (_e244.z < 1f)) {
        {
            let _e249 = sn_1;
            uvc_2 = clamp(((_e249.xy * 0.5f) + vec2(0.5f)), vec2(0.0005f), vec2(0.9995f));
            let _e262 = uvc_2;
            let _e264 = sn_1;
            let _e268 = vec4<f32>(_e262.x, _e262.y, 0f, _e264.z);
            let _e273 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e268.xy, i32(_e268.z), _e268.w);
            lit_1 = _e273;
            let _e275 = frame;
            if (_e275.shadow_far_bias.y <= 0.5f) {
                {
                    let _e280 = lit_1;
                    let _e284 = edge_n_1;
                    lit_1 = mix(_e280, 1f, smoothstep(0.8f, 1f, _e284));
                }
            }
            let _e287 = lit_1;
            return _e287;
        }
    }
    let _e288 = frame;
    if (_e288.shadow_far_bias.y > 0.5f) {
        {
            let _e293 = frame;
            let _e295 = p_9;
            let _e296 = nh_1;
            let _e297 = frame;
            let _e301 = (_e295 + (_e296 * _e297.shadow_far_bias.x));
            sf_4 = (_e293.shadow_matrix_far * vec4<f32>(_e301.x, _e301.y, _e301.z, 1f));
            let _e309 = sf_4;
            let _e312 = sf_4;
            edge_f_4 = max(abs(_e309.x), abs(_e312.y));
            let _e317 = edge_f_4;
            let _e320 = sf_4;
            let _e325 = sf_4;
            if (((_e317 < 1f) && (_e320.z > 0f)) && (_e325.z < 1f)) {
                {
                    let _e330 = sf_4;
                    uvc_3 = clamp(((_e330.xy * 0.5f) + vec2(0.5f)), vec2(0.0005f), vec2(0.9995f));
                    let _e343 = uvc_3;
                    let _e345 = sf_4;
                    let _e349 = vec4<f32>(_e343.x, _e343.y, 1f, _e345.z);
                    let _e354 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e349.xy, i32(_e349.z), _e349.w);
                    lit_2 = _e354;
                    let _e356 = lit_2;
                    let _e360 = edge_f_4;
                    return mix(_e356, 1f, smoothstep(0.88f, 1f, _e360));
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
    let _e207 = fast_1tap_1;
    if ((kMobileFast && _e207) && !(kThreeCascades)) {
        let _e211 = p_11;
        let _e212 = n_5;
        let _e213 = sun_shadow_fast_1tap(_e211, _e212);
        return _e213;
    }
    let _e222 = p_11;
    let _e223 = n_5;
    let _e240 = select_sun_cascade(_e222, _e223, (&sc_1), (&layer_4), (&c_scale), (&fade_out), (&use_pcss), (&sc2_), (&layer2_), (&blend));
    if !(_e240) {
        return 1f;
    }
    let _e243 = allow_pcss_1;
    let _e244 = use_pcss;
    if (_e243 && _e244) {
        let _e246 = frame;
        local_17 = _e246.shadow_mid_bias.z;
    } else {
        local_17 = 0f;
    }
    let _e251 = local_17;
    pcss_mode_2 = _e251;
    let _e253 = sc_1;
    let _e254 = layer_4;
    let _e255 = pcss_mode_2;
    let _e256 = c_scale;
    let _e257 = fast_1tap_1;
    let _e258 = use_pcss;
    let _e261 = sample_cascade_pcss(_e253, _e254, _e255, _e256, (_e257 || !(_e258)));
    lit_3 = _e261;
    let _e263 = blend;
    if (_e263 > 0.001f) {
        {
            let _e266 = lit_3;
            let _e267 = sc2_;
            let _e268 = layer2_;
            let _e270 = sample_cascade_pcf(_e267, _e268, true);
            let _e271 = blend;
            lit_3 = mix(_e266, _e270, _e271);
        }
    }
    let _e273 = lit_3;
    let _e275 = fade_out;
    return clamp(mix(_e273, 1f, _e275), 0f, 1f);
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
    let _e211 = p_13;
    let _e212 = n_7;
    let _e229 = select_sun_cascade(_e211, _e212, (&sc_2), (&layer_5), (&c_scale_1), (&fade_out_1), (&use_pcss_1), (&sc2_1), (&layer2_1), (&blend_1));
    if !(_e229) {
        return 1f;
    }
    let _e232 = sc_2;
    let _e233 = layer_5;
    let _e234 = use_pcss_1;
    let _e236 = sample_cascade_pcf(_e232, _e233, !(_e234));
    lit_4 = _e236;
    let _e238 = blend_1;
    if (_e238 > 0.001f) {
        {
            let _e241 = lit_4;
            let _e242 = sc2_1;
            let _e243 = layer2_1;
            let _e245 = sample_cascade_pcf(_e242, _e243, true);
            let _e246 = blend_1;
            lit_4 = mix(_e241, _e245, _e246);
        }
    }
    let _e248 = lit_4;
    let _e250 = fade_out_1;
    return clamp(mix(_e248, 1f, _e250), 0f, 1f);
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
    let _e211 = dxy_1;
    dxy_h = vec2<f32>(_e211);
    let _e215 = dxy_h;
    let _e216 = dxy_h;
    nz = sqrt(max((1f - dot(_e215, _e216)), 0.01f));
    let _e223 = n_9;
    nh_2 = vec3<f32>(_e223);
    let _e226 = dp2_1;
    let _e227 = nh_2;
    dp2perp = cross(_e226, _e227);
    let _e230 = nh_2;
    let _e231 = dp1_1;
    dp1perp = cross(_e230, _e231);
    let _e234 = dp2perp;
    let _e235 = duv1_1;
    let _e238 = dp1perp;
    let _e239 = duv2_1;
    T = ((_e234 * _e235.x) + (_e238 * _e239.x));
    let _e244 = dp2perp;
    let _e245 = duv1_1;
    let _e248 = dp1perp;
    let _e249 = duv2_1;
    B = ((_e244 * _e245.y) + (_e248 * _e249.y));
    let _e254 = T;
    let _e255 = T;
    let _e257 = B;
    let _e258 = B;
    invmax = inverseSqrt((max(dot(_e254, _e255), dot(_e257, _e258)) + 0.00000001f));
    let _e265 = invmax;
    if (_e265 > 1000f) {
        let _e268 = n_9;
        return _e268;
    }
    let _e269 = dxy_h;
    let _e271 = invmax;
    sx = (_e269.x * _e271);
    let _e274 = dxy_h;
    let _e276 = invmax;
    sy = (_e274.y * _e276);
    let _e279 = T;
    let _e280 = sx;
    let _e282 = B;
    let _e283 = sy;
    let _e286 = nh_2;
    let _e287 = nz;
    r_2 = (((_e279 * _e280) + (_e282 * _e283)) + (_e286 * _e287));
    let _e291 = r_2;
    let _e292 = r_2;
    rl2_ = dot(_e291, _e292);
    let _e295 = rl2_;
    let _e298 = rl2_;
    if ((_e295 > 0.000001f) && (_e298 < 1000000000000f)) {
        let _e302 = r_2;
        let _e303 = rl2_;
        local_18 = vec3<f32>((_e302 * inverseSqrt(_e303)));
    } else {
        let _e307 = n_9;
        local_18 = _e307;
    }
    let _e309 = local_18;
    return _e309;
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
    let _e209 = n_11;
    let _e210 = dp1_3;
    let _e211 = dp2_3;
    let _e212 = uv_7;
    let _e213 = dpdx(_e212);
    let _e214 = uv_7;
    let _e215 = dpdy(_e214);
    let _e216 = dxy_3;
    let _e217 = perturb_normal_dxy_dp_duv(_e209, _e210, _e211, _e213, _e215, _e216);
    return _e217;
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
    let _e207 = n_13;
    let _e208 = pos_1;
    let _e209 = dpdx(_e208);
    let _e210 = pos_1;
    let _e211 = dpdy(_e210);
    let _e212 = uv_9;
    let _e213 = dxy_5;
    let _e214 = perturb_normal_dxy_dp(_e207, _e209, _e211, _e212, _e213);
    return _e214;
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
    let _e207 = n_15;
    let _e208 = pos_3;
    let _e209 = uv_11;
    let _e210 = nm_xy_1;
    let _e216 = perturb_normal_dxy(_e207, _e208, _e209, ((_e210 * 2f) - vec2(1f)));
    return _e216;
}

fn render_to_game_dir(d_5: vec3<f32>) -> vec3<f32> {
    var d_6: vec3<f32>;

    d_6 = d_5;
    let _e201 = d_6;
    let _e202 = frame;
    let _e206 = d_6;
    let _e207 = frame;
    let _e211 = d_6;
    let _e212 = frame;
    return normalize(vec3<f32>(dot(_e201, _e202.env_basis_x.xyz), dot(_e206, _e207.env_basis_y.xyz), dot(_e211, _e212.env_basis_z.xyz)));
}

fn hex_hash22_(p_14: vec2<f32>) -> vec2<f32> {
    var p_15: vec2<f32>;
    var p3_: vec3<f32>;

    p_15 = p_14;
    let _e201 = p_15;
    p3_ = fract((vec3<f32>(_e201.xyx) * vec3<f32>(0.1031f, 0.103f, 0.0973f)));
    let _e211 = p3_;
    let _e212 = p3_;
    let _e213 = p3_;
    p3_ = (_e211 + vec3(dot(_e212, (_e213.yzx + vec3(33.33f)))));
    let _e221 = p3_;
    let _e223 = p3_;
    let _e226 = p3_;
    return fract(((_e221.xx + _e223.yz) * _e226.zy));
}

fn hex_rot_v(cs: vec2<f32>, v_1: vec2<f32>) -> vec2<f32> {
    var cs_1: vec2<f32>;
    var v_2: vec2<f32>;

    cs_1 = cs;
    v_2 = v_1;
    let _e203 = cs_1;
    let _e205 = v_2;
    let _e208 = cs_1;
    let _e210 = v_2;
    let _e214 = cs_1;
    let _e217 = v_2;
    let _e220 = cs_1;
    let _e222 = v_2;
    return vec2<f32>(((_e203.x * _e205.x) + (_e208.y * _e210.y)), ((-(_e214.y) * _e217.x) + (_e220.x * _e222.y)));
}

fn hex_rot_t(cs_2: vec2<f32>, v_3: vec2<f32>) -> vec2<f32> {
    var cs_3: vec2<f32>;
    var v_4: vec2<f32>;

    cs_3 = cs_2;
    v_4 = v_3;
    let _e203 = cs_3;
    let _e205 = v_4;
    let _e208 = cs_3;
    let _e210 = v_4;
    let _e214 = cs_3;
    let _e216 = v_4;
    let _e219 = cs_3;
    let _e221 = v_4;
    return vec2<f32>(((_e203.x * _e205.x) - (_e208.y * _e210.y)), ((_e214.y * _e216.x) + (_e219.x * _e221.y)));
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
    let _e204 = uv_13;
    let _e205 = kScale;
    st = (_e204 * _e205);
    let _e217 = to_grid;
    let _e218 = st;
    g = (_e217 * _e218);
    let _e221 = g;
    gi = floor(_e221);
    let _e224 = g;
    gf = fract(_e224);
    let _e233 = gf;
    let _e235 = gf;
    if (_e233.x > _e235.y) {
        {
            let _e238 = gi;
            v1_ = _e238;
            let _e239 = gi;
            v2_ = (_e239 + vec2<f32>(1f, 0f));
            let _e244 = gi;
            v3_ = (_e244 + vec2<f32>(1f, 1f));
            let _e250 = gf;
            w1_ = f32((1f - _e250.x));
            let _e254 = gf;
            let _e256 = gf;
            w2_ = f32((_e254.x - _e256.y));
            let _e260 = gf;
            w3_ = f32(_e260.y);
        }
    } else {
        {
            let _e263 = gi;
            v1_ = _e263;
            let _e264 = gi;
            v2_ = (_e264 + vec2<f32>(0f, 1f));
            let _e269 = gi;
            v3_ = (_e269 + vec2<f32>(1f, 1f));
            let _e275 = gf;
            w1_ = f32((1f - _e275.y));
            let _e279 = gf;
            let _e281 = gf;
            w2_ = f32((_e279.y - _e281.x));
            let _e285 = gf;
            w3_ = f32(_e285.x);
        }
    }
    let _e288 = v1_;
    let _e289 = hex_hash22_(_e288);
    h1_ = _e289;
    let _e291 = v2_;
    let _e292 = hex_hash22_(_e291);
    h2_ = _e292;
    let _e294 = v3_;
    let _e295 = hex_hash22_(_e294);
    h3_ = _e295;
    let _e297 = h1_;
    a1_ = (_e297.x * 6.2831855f);
    let _e302 = h2_;
    a2_ = (_e302.x * 6.2831855f);
    let _e307 = h3_;
    a3_ = (_e307.x * 6.2831855f);
    let _e314 = a1_;
    let _e316 = a1_;
    s_5.cs1_ = vec2<f32>(cos(_e314), sin(_e316));
    let _e320 = a2_;
    let _e322 = a2_;
    s_5.cs2_ = vec2<f32>(cos(_e320), sin(_e322));
    let _e326 = a3_;
    let _e328 = a3_;
    s_5.cs3_ = vec2<f32>(cos(_e326), sin(_e328));
    let _e332 = s_5;
    let _e334 = uv_13;
    let _e335 = hex_rot_v(_e332.cs1_, _e334);
    let _e336 = h1_;
    s_5.uv1_ = (_e335 + _e336);
    let _e339 = s_5;
    let _e341 = uv_13;
    let _e342 = hex_rot_v(_e339.cs2_, _e341);
    let _e343 = h2_;
    s_5.uv2_ = (_e342 + _e343);
    let _e346 = s_5;
    let _e348 = uv_13;
    let _e349 = hex_rot_v(_e346.cs3_, _e348);
    let _e350 = h3_;
    s_5.uv3_ = (_e349 + _e350);
    let _e352 = w1_;
    let _e353 = w2_;
    let _e354 = w3_;
    (*base_w) = pow(max(vec3<f32>(_e352, _e353, _e354), vec3(0f)), vec3(5f));
    let _e362 = s_5;
    return _e362;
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
    let _e207 = c1_1;
    let _e214 = c2_1;
    let _e221 = c3_1;
    lum = vec3<f32>(dot(_e207.xyz, vec3<f32>(0.299f, 0.587f, 0.114f)), dot(_e214.xyz, vec3<f32>(0.299f, 0.587f, 0.114f)), dot(_e221.xyz, vec3<f32>(0.299f, 0.587f, 0.114f)));
    let _e230 = base_w_2;
    let _e231 = lum;
    w = (_e230 * exp2((_e231 * 0.5f)));
    let _e237 = w;
    let _e238 = w;
    let _e240 = w;
    let _e243 = w;
    return (_e237 / vec3(max(((_e238.x + _e240.y) + _e243.z), 0.00001f)));
}

fn water_overlay(base_v: vec2<f32>, blend_v: vec2<f32>) -> vec2<f32> {
    var base_v_1: vec2<f32>;
    var blend_v_1: vec2<f32>;

    base_v_1 = base_v;
    blend_v_1 = blend_v;
    let _e204 = base_v_1;
    let _e206 = blend_v_1;
    let _e213 = base_v_1;
    let _e218 = blend_v_1;
    let _e224 = base_v_1;
    return mix(((2f * _e204) * _e206), (vec2(1f) - ((2f * (vec2(1f) - _e213)) * (vec2(1f) - _e218))), step(vec2(0.5f), _e224));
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
    var c_body: vec3<f32>;
    var c_base: vec3<f32>;
    var sun_above: f32;
    var h_w: vec3<f32>;
    var nh_3: f32;
    var local_52: f32;
    var shade_w: f32;
    var spec_col: vec3<f32>;
    var w_col: vec3<f32>;
    var local_53: i32;
    var hl_cap_w: i32;
    var hl_count_w: i32;
    var hl_night_w: f32;
    var local_54: f32;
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
    var local_55: f32;
    var base_opac: f32;
    var wa: f32;
    var local_56: vec4<f32>;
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
    var local_57: vec4<f32>;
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
    var local_58: f32;
    var rn_spec: f32;
    var r_mod: vec3<f32>;
    var vc: vec3<f32>;
    var local_59: vec3<f32>;
    var vc_1: vec3<f32>;
    var local_60: vec3<f32>;
    var add_col: vec4<f32>;
    var t_sec_1: f32;
    var base_uv: vec2<f32>;
    var f1_: vec4<f32>;
    var f2_: vec4<f32>;
    var op: vec4<f32>;
    var local_61: f32;
    var sun_above_a: f32;
    var foam_lit: vec3<f32>;
    var add_lin: vec3<f32>;
    var a_fw: f32;
    var local_62: f32;
    var n_16: vec3<f32>;
    var spec_slot_is_norm_b: bool = false;
    var explicit_norm_b: bool;
    var sp_avg: vec4<f32>;
    var local_63: f32;
    var local_64: f32;
    var local_65: f32;
    var nm_near: f32;
    var local_66: f32;
    var local_67: f32;
    var local_68: f32;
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
    var local_69: vec3<f32>;
    var n_h0_: vec3<f32>;
    var n_h1_: vec3<f32>;
    var n_m: vec3<f32>;
    var n_l2_: f32;
    var local_70: vec3<f32>;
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
    var local_71: vec3<f32>;
    var sh_pos: vec3<f32>;
    var local_72: vec3<f32>;
    var s_val: f32;
    var local_73: f32;
    var local_74: f32;
    var shade: f32;
    var local_75: f32;
    var ibl_amb: f32;
    var is_prop_pix: bool;
    var is_veg_pix: bool;
    var local_76: f32;
    var day_bounce: f32;
    var local_77: f32;
    var local_78: f32;
    var amb_day_gain: f32;
    var local_79: vec3<f32>;
    var hemi_amb: vec3<f32>;
    var emissive_force: f32;
    var has_lm: bool;
    var has_em: bool;
    var lm_irrad: vec3<f32> = vec3(0f);
    var lm_gain: f32;
    var is_terrain_or_road: bool;
    var local_80: f32;
    var vcol_a_dark: f32;
    var albedo_shaded: vec3<f32>;
    var local_81: vec3<f32>;
    var sh_amb_mod: vec3<f32>;
    var local_82: f32;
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
    var local_83: f32;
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
    var local_84: f32;
    var dirt_road: f32;
    var road_asphalt_w: f32;
    var road_day: f32;
    var nv_road: f32;
    var road_refl_dir: vec3<f32>;
    var rs_dot: f32;
    var rs2_: f32;
    var local_85: f32;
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
    var local_86: vec3<f32>;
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
    var road_spec_scale: f32 = 0.6f;
    var road_gloss: f32 = 24f;
    var rp: vec2<f32>;
    var local_87: f32;
    var aa_gloss_cap: f32;
    var eff_gloss: f32;
    var local_88: f32;
    var fres_r: f32;
    var nh_r: f32;
    var nh_r2_: f32;
    var road_sun_vis: f32;
    var local_89: f32;
    var broad_spec: f32;
    var spec_r: f32;
    var local_90: f32;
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
    var local_91: i32;
    var local_92: i32;
    var hl_cap: i32;
    var hl_count: i32;
    var hl_night: f32;
    var local_93: f32;
    var hl_max_dist: f32;
    var local_94: f32;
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
    var local_95: vec3<f32>;
    var hl_road_spec: vec3<f32>;
    var local_96: i32;
    var dyn_cap: i32;
    var dyn_count: i32;
    var dyn_diff: vec3<f32> = vec3(0f);
    var dyn_spec: vec3<f32> = vec3(0f);
    var local_97: f32;
    var w_spec_pow: f32;
    var local_98: f32;
    var local_99: f32;
    var local_100: f32;
    var w_spec_gain: f32;
    var local_101: f32;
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
    var local_102: f32;
    var dyn_day_atten: f32;
    var lcol: vec3<f32>;
    var H_l: vec3<f32>;
    var nh_l: f32;
    var spec_s: f32;
    var lit_flag: f32;
    var em_gain: f32;
    var em_uv_1: vec2<f32>;
    var local_103: vec3<f32>;
    var em_1: vec3<f32>;
    var ip: vec2<f32>;
    var amb: vec3<f32>;
    var local_104: f32;
    var ao_i: f32;
    var alpha: f32 = 1f;
    var c4_: vec2<f32>;
    var mask_s: vec4<f32>;
    var local_105: f32;
    var mask_val: f32;
    var local_106: f32;
    var noise_v: f32;
    var gain: f32;
    var namp: f32;
    var fade: f32;
    var local_107: f32;
    var encoded_2: vec3<f32>;

    let _e199 = draw;
    blend_2 = u32((_e199.params.x + 0.5f));
    let _e206 = draw;
    flags = u32(round(_e206.params.y));
    let _e220 = flags;
    need_quad_uv_deriv = (((kWorldPassMode != 4i) && !((kMobileFast && (kWorldPassMode == 2i)))) && (!(kMobileFast) || ((_e220 & 561152u) != 0u)));
    let _e240 = flags;
    need_quad_pos_deriv = (((kWorldPassMode != 4i) && !((kMobileFast && (kWorldPassMode == 2i)))) && (!(kMobileFast) || ((_e240 & kFlagNormalMap) != 0u)));
    let _e247 = need_quad_pos_deriv;
    if _e247 {
        let _e248 = v_position_1;
        let _e249 = dpdx(_e248);
        local_19 = _e249;
    } else {
        local_19 = vec3(0f);
    }
    let _e253 = local_19;
    dp1_quad = _e253;
    let _e255 = need_quad_pos_deriv;
    if _e255 {
        let _e256 = v_position_1;
        let _e257 = dpdy(_e256);
        local_20 = _e257;
    } else {
        local_20 = vec3(0f);
    }
    let _e261 = local_20;
    dp2_quad = _e261;
    let _e263 = need_quad_uv_deriv;
    if _e263 {
        let _e264 = v_uv0_1;
        let _e265 = dpdx(_e264);
        local_21 = _e265;
    } else {
        local_21 = vec2(0f);
    }
    let _e269 = local_21;
    uv0_dx_quad = _e269;
    let _e271 = need_quad_uv_deriv;
    if _e271 {
        let _e272 = v_uv0_1;
        let _e273 = dpdy(_e272);
        local_22 = _e273;
    } else {
        local_22 = vec2(0f);
    }
    let _e277 = local_22;
    uv0_dy_quad = _e277;
    let _e287 = flags;
    if ((((kWorldPassMode != 2i) && (kWorldPassMode != 4i)) && (kWorldPassMode != 5i)) && ((_e287 & kFlagSky) != 0u)) {
        {
            let _e292 = v_position_1;
            let _e294 = draw;
            let _e298 = draw;
            let _e302 = sky_colour(normalize(_e292), normalize(_e294.up.xyz), normalize(_e298.sun.xyz));
            let _e303 = sky_grade(_e302);
            let _e304 = out_rgb(_e303);
            out_color = vec4<f32>(_e304.x, _e304.y, _e304.z, 1f);
            return;
        }
    } else {
        {
            let _e322 = flags;
            let _e327 = blend_2;
            if ((((kWorldPassMode == 2i) || (kWorldPassMode == 4i)) && ((_e322 & kFlagTextured) != 0u)) && (_e327 == kCoverage)) {
                {
                    let _e330 = v_uv0_1;
                    let _e331 = draw;
                    let _e335 = textureSample(albedo_tex, albedo_smp, (_e330 * _e331.tint.xy));
                    early_cutout_t = _e335;
                    if kMobileFast {
                        {
                            let _e336 = early_cutout_t;
                            if (_e336.w >= 0.85f) {
                                local_23 = 1f;
                            } else {
                                let _e341 = early_cutout_t;
                                local_23 = clamp(((_e341.w - 0.36f) * 8f), 0f, 1f);
                            }
                            let _e351 = local_23;
                            early_a2c_alpha = _e351;
                        }
                    } else {
                        {
                            let _e352 = early_cutout_t;
                            let _e354 = fwidth(_e352.w);
                            a_fw_e = clamp(max(_e354, 0.0001f), 0.015f, 0.16f);
                            let _e361 = early_cutout_t;
                            if (_e361.w >= 0.85f) {
                                local_24 = 1f;
                            } else {
                                let _e366 = early_cutout_t;
                                let _e370 = a_fw_e;
                                local_24 = clamp((((_e366.w - 0.42f) / _e370) + 0.5f), 0f, 1f);
                            }
                            let _e378 = local_24;
                            early_a2c_alpha = _e378;
                        }
                    }
                    let _e379 = flags;
                    let _e383 = early_cutout_t;
                    let _e388 = early_a2c_alpha;
                    if ((((_e379 & kFlagAlphaTest) != 0u) && (_e383.w < 0.42f)) || (_e388 <= 0.004f)) {
                        discard;
                    }
                    have_early_cutout = true;
                }
            }
            let _e393 = draw;
            swap = _e393.sun.w;
            let _e397 = swap;
            let _e400 = swap;
            has_swap_dither = ((_e397 < 1.5f) || (_e400 > 2.5f));
            let _e407 = frame;
            if (_e407.world_fade.y > 0f) {
                {
                    let _e412 = flags;
                    if ((_e412 & kFlagBillboard) != 0u) {
                        {
                            let _e416 = v_fade_1;
                            let _e420 = v_fade_1;
                            has_lod_dither = ((_e416.x < 0.999f) || (_e420.y > 0.001f));
                        }
                    } else {
                        if (kWorldPassMode != 4i) {
                            {
                                let _e427 = flags;
                                if ((_e427 & kFlagLodNear) != 0u) {
                                    {
                                        let _e431 = v_fade_1;
                                        has_lod_dither = (_e431.x > 0.001f);
                                    }
                                } else {
                                    let _e435 = flags;
                                    if ((_e435 & kFlagLodFar) != 0u) {
                                        {
                                            let _e439 = v_fade_1;
                                            let _e443 = v_fade_1;
                                            has_lod_dither = ((_e439.y > 0.001f) || (_e443.x < 0.999f));
                                        }
                                    } else {
                                        let _e448 = flags;
                                        if ((_e448 & kFlagLodOne) != 0u) {
                                            {
                                                let _e452 = v_fade_1;
                                                has_lod_dither = (_e452.y > 0.001f);
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
            let _e456 = has_swap_dither;
            let _e457 = has_lod_dither;
            if (_e456 || _e457) {
                {
                    let _e459 = dither_threshold();
                    door = _e459;
                    let _e461 = swap;
                    if (_e461 < 1.5f) {
                        let _e464 = door;
                        let _e465 = swap;
                        local_25 = (_e464 >= _e465);
                    } else {
                        let _e467 = swap;
                        let _e470 = door;
                        let _e471 = swap;
                        local_25 = ((_e467 > 2.5f) && (_e470 < (_e471 - 3f)));
                    }
                    let _e477 = local_25;
                    if _e477 {
                        discard;
                    }
                    let _e478 = flags;
                    let _e482 = frame;
                    if (((_e478 & kFlagBillboard) != 0u) && (_e482.world_fade.y > 0f)) {
                        {
                            let _e488 = door;
                            let _e489 = v_fade_1;
                            let _e492 = door;
                            let _e493 = v_fade_1;
                            if ((_e488 >= _e489.x) || (_e492 < _e493.y)) {
                                discard;
                            }
                        }
                    } else {
                        let _e499 = flags;
                        let _e509 = frame;
                        if (((kWorldPassMode != 4i) && ((_e499 & 896u) != 0u)) && (_e509.world_fade.y > 0f)) {
                            {
                                let _e515 = v_fade_1;
                                s_6 = _e515.x;
                                let _e518 = v_fade_1;
                                e_4 = _e518.y;
                                let _e521 = flags;
                                if ((_e521 & kFlagLodNear) != 0u) {
                                    let _e525 = door;
                                    let _e526 = s_6;
                                    local_26 = (_e525 < _e526);
                                } else {
                                    let _e528 = door;
                                    let _e529 = e_4;
                                    let _e531 = flags;
                                    let _e535 = door;
                                    let _e536 = s_6;
                                    local_26 = ((_e528 < _e529) || (((_e531 & kFlagLodFar) != 0u) && (_e535 >= _e536)));
                                }
                                let _e541 = local_26;
                                if _e541 {
                                    discard;
                                }
                            }
                        }
                    }
                }
            }
            if (kWorldPassMode == 4i) {
                {
                    let _e544 = draw;
                    bb_up = _e544.up.xyz;
                    let _e548 = draw;
                    bb_sun = _e548.sun.xyz;
                    let _e552 = frame;
                    let _e555 = v_position_1;
                    bb_to_eye = (_e552.eye.xyz - _e555);
                    let _e558 = bb_to_eye;
                    bb_eye_dist = length(_e558);
                    let _e561 = bb_to_eye;
                    let _e562 = bb_eye_dist;
                    bb_view = vec3<f32>((_e561 / vec3(max(_e562, 0.0001f))));
                    let _e569 = v_normal_1;
                    let _e570 = v_normal_1;
                    if (dot(_e569, _e570) > 0.00000001f) {
                        let _e574 = v_normal_1;
                        local_27 = normalize(_e574);
                    } else {
                        let _e576 = bb_up;
                        local_27 = _e576;
                    }
                    let _e578 = local_27;
                    bb_n = _e578;
                    let _e580 = frame;
                    if (_e580.sun_color.w >= 0f) {
                        let _e585 = frame;
                        local_28 = _e585.sun_color.xyz;
                    } else {
                        local_28 = kSunColour;
                    }
                    let _e589 = local_28;
                    bb_sun_col = _e589;
                    let _e591 = frame;
                    if (_e591.sun_color.w >= 0f) {
                        let _e596 = frame;
                        local_29 = _e596.sky_color.xyz;
                    } else {
                        local_29 = kSkyColour;
                    }
                    let _e600 = local_29;
                    bb_sky_col = _e600;
                    let _e602 = frame;
                    if (_e602.sun_color.w >= 0f) {
                        let _e607 = frame;
                        local_30 = _e607.ground_color.xyz;
                    } else {
                        local_30 = kGroundColour;
                    }
                    let _e611 = local_30;
                    bb_gnd_col = _e611;
                    let _e613 = frame;
                    if (_e613.sun_color.w >= 0f) {
                        let _e618 = frame;
                        local_31 = clamp(_e618.sun_color.w, 0f, 1f);
                    } else {
                        let _e624 = frame;
                        local_31 = clamp(_e624.shadow.z, 0f, 1f);
                    }
                    let _e631 = local_31;
                    bb_sh_scale = _e631;
                    let _e633 = early_cutout_t;
                    let _e636 = v_colour_1;
                    bb_albedo = (_e633.xyz * (1.85f * pow(max(_e636.xyz, vec3(0f)), vec3(1.35f))));
                    let _e647 = bb_n;
                    let _e648 = bb_sun;
                    bb_ndl = max(dot(_e647, _e648), 0f);
                    let _e655 = bb_sh_scale;
                    let _e660 = bb_eye_dist;
                    if ((_e655 > 0.001f) && ((!(kMobileFast) || kThreeCascades) || (_e660 < 420f))) {
                        {
                            let _e665 = v_position_1;
                            let _e666 = bb_up;
                            let _e669 = sun_shadow(_e665, _e666, false, true);
                            bb_sv = _e669;
                            let _e673 = bb_sv;
                            bb_raw_sh = mix(0.32f, 1f, _e673);
                        }
                    }
                    let _e676 = bb_raw_sh;
                    let _e677 = bb_sh_scale;
                    bb_shade = mix(1f, _e676, _e677);
                    let _e683 = bb_up;
                    let _e684 = bb_sun;
                    let _e688 = frame;
                    bb_day_bounce = (smoothstep(-0.02f, 0.18f, dot(_e683, _e684)) * (1f - clamp(_e688.sky_color.w, 0f, 1f)));
                    let _e697 = bb_gnd_col;
                    let _e698 = bb_sky_col;
                    let _e701 = bb_n;
                    let _e702 = bb_up;
                    let _e710 = bb_day_bounce;
                    bb_hemi = (mix(_e697, _e698, vec3((0.5f + (0.5f * dot(_e701, _e702))))) * mix(1f, 1.24f, _e710));
                    let _e714 = bb_albedo;
                    let _e715 = bb_sun_col;
                    let _e718 = bb_day_bounce;
                    let _e721 = bb_ndl;
                    let _e723 = bb_shade;
                    let _e725 = bb_hemi;
                    let _e728 = draw;
                    bb_col = ((_e714 * ((((_e715 * mix(1f, 1.36f, _e718)) * _e721) * _e723) + _e725)) * _e728.up.w);
                    let _e735 = bb_up;
                    let _e736 = bb_sun;
                    bb_sss_vis = smoothstep(0.02f, 0.22f, clamp(dot(_e735, _e736), 0f, 1f));
                    let _e743 = bb_sss_vis;
                    if (_e743 > 0.001f) {
                        {
                            let _e746 = bb_view;
                            let _e747 = bb_sun;
                            bb_bsd = clamp(dot(_e746, -(_e747)), 0f, 1f);
                            let _e754 = bb_bsd;
                            bb_bs = pow(_e754, 1.8f);
                            let _e758 = bb_n;
                            let _e760 = bb_sun;
                            bb_rw = clamp(((dot(-(_e758), _e760) * 0.5f) + 0.5f), 0f, 1f);
                            let _e770 = bb_col;
                            let _e771 = bb_albedo;
                            let _e777 = bb_sun_col;
                            let _e779 = bb_bs;
                            let _e782 = bb_rw;
                            let _e789 = bb_shade;
                            let _e793 = bb_sss_vis;
                            let _e796 = draw;
                            bb_col = (_e770 + ((((((_e771 * vec3<f32>(1.26f, 1.08f, 0.74f)) * _e777) * ((_e779 * 0.62f) + (_e782 * 0.38f))) * mix(0.5f, 1f, _e789)) * (0.66f * _e793)) * _e796.up.w));
                        }
                    }
                    let _e801 = bb_col;
                    let _e802 = bb_eye_dist;
                    let _e803 = bb_view;
                    let _e805 = bb_up;
                    let _e806 = bb_sun;
                    let _e807 = apply_haze_dir(_e801, _e802, -(_e803), _e805, _e806);
                    bb_col = _e807;
                    let _e808 = bb_col;
                    let _e809 = out_rgb(_e808);
                    let _e810 = early_a2c_alpha;
                    out_color = vec4<f32>(_e809.x, _e809.y, _e809.z, _e810);
                    return;
                }
            } else {
                if (kMobileFast && (kWorldPassMode == 2i)) {
                    {
                        let _e818 = draw;
                        cov_up = _e818.up.xyz;
                        let _e822 = draw;
                        cov_sun = _e822.sun.xyz;
                        let _e826 = frame;
                        let _e829 = v_position_1;
                        cov_to_eye = (_e826.eye.xyz - _e829);
                        let _e832 = cov_to_eye;
                        cov_eye_dist = length(_e832);
                        let _e835 = cov_to_eye;
                        let _e836 = cov_eye_dist;
                        cov_view = vec3<f32>((_e835 / vec3(max(_e836, 0.0001f))));
                        let _e843 = v_normal_1;
                        let _e844 = v_normal_1;
                        if (dot(_e843, _e844) > 0.00000001f) {
                            let _e848 = v_normal_1;
                            local_32 = normalize(_e848);
                        } else {
                            let _e850 = cov_up;
                            local_32 = _e850;
                        }
                        let _e852 = local_32;
                        cov_n = _e852;
                        let _e854 = cov_n;
                        let _e855 = cov_view;
                        if (dot(_e854, _e855) < 0f) {
                            let _e859 = cov_n;
                            cov_n = -(_e859);
                        }
                        let _e861 = have_early_cutout;
                        if _e861 {
                            let _e862 = early_cutout_t;
                            local_34 = _e862;
                        } else {
                            let _e863 = flags;
                            if ((_e863 & kFlagTextured) != 0u) {
                                let _e867 = v_uv0_1;
                                let _e868 = draw;
                                let _e872 = textureSample(albedo_tex, albedo_smp, (_e867 * _e868.tint.xy));
                                local_33 = _e872;
                            } else {
                                let _e873 = draw;
                                let _e875 = _e873.tint.xyz;
                                local_33 = vec4<f32>(_e875.x, _e875.y, _e875.z, 1f);
                            }
                            let _e882 = local_33;
                            local_34 = _e882;
                        }
                        let _e884 = local_34;
                        cov_t = _e884;
                        let _e886 = flags;
                        if ((_e886 & kFlagVertexLit) != 0u) {
                            {
                                let _e890 = v_colour_1;
                                cvc = max(_e890.xyz, vec3(0f));
                                let _e896 = cov_t;
                                let _e898 = cov_t;
                                let _e900 = cvc;
                                let _e901 = cvc;
                                let _e903 = (_e898.xyz * (_e900 * _e901));
                                cov_t.x = _e903.x;
                                cov_t.y = _e903.y;
                                cov_t.z = _e903.z;
                            }
                        }
                        let _e910 = flags;
                        if ((_e910 & kFlagAoMap) != 0u) {
                            let _e916 = v_uv2_1;
                            let _e917 = textureSample(ao_map_tex, ao_map_smp, _e916);
                            local_35 = (0.05f + (0.95f * _e917.y));
                        } else {
                            local_35 = 1f;
                        }
                        let _e923 = local_35;
                        cov_ao = _e923;
                        let _e925 = frame;
                        if (_e925.sun_color.w >= 0f) {
                            let _e930 = frame;
                            local_36 = _e930.sun_color.xyz;
                        } else {
                            local_36 = kSunColour;
                        }
                        let _e934 = local_36;
                        cov_sun_col = _e934;
                        let _e936 = frame;
                        if (_e936.sun_color.w >= 0f) {
                            let _e941 = frame;
                            local_37 = _e941.sky_color.xyz;
                        } else {
                            local_37 = kSkyColour;
                        }
                        let _e945 = local_37;
                        cov_sky_col = _e945;
                        let _e947 = frame;
                        if (_e947.sun_color.w >= 0f) {
                            let _e952 = frame;
                            local_38 = _e952.ground_color.xyz;
                        } else {
                            local_38 = kGroundColour;
                        }
                        let _e956 = local_38;
                        cov_gnd_col = _e956;
                        let _e958 = frame;
                        if (_e958.sun_color.w >= 0f) {
                            let _e963 = frame;
                            local_39 = clamp(_e963.sun_color.w, 0f, 1f);
                        } else {
                            let _e969 = frame;
                            local_39 = clamp(_e969.shadow.z, 0f, 1f);
                        }
                        let _e976 = local_39;
                        cov_sh_scale = _e976;
                        let _e978 = cov_n;
                        let _e979 = cov_sun;
                        cov_ndl = max(dot(_e978, _e979), 0f);
                        let _e986 = cov_sh_scale;
                        let _e989 = cov_ndl;
                        let _e995 = cov_eye_dist;
                        if (((_e986 > 0.001f) && (_e989 > 0f)) && ((!(kMobileFast) || kThreeCascades) || (_e995 < 420f))) {
                            {
                                let _e1000 = v_position_1;
                                let _e1001 = cov_n;
                                let _e1004 = sun_shadow(_e1000, _e1001, false, true);
                                cov_raw_sh = _e1004;
                            }
                        }
                        let _e1006 = cov_raw_sh;
                        let _e1007 = cov_sh_scale;
                        cov_shade = mix(1f, _e1006, _e1007);
                        let _e1010 = flags;
                        cov_is_prop = ((_e1010 & 896u) != 0u);
                        let _e1023 = cov_up;
                        let _e1024 = cov_sun;
                        let _e1028 = frame;
                        cov_day_bounce = (smoothstep(-0.02f, 0.18f, dot(_e1023, _e1024)) * (1f - clamp(_e1028.sky_color.w, 0f, 1f)));
                        let _e1037 = cov_is_prop;
                        if _e1037 {
                            let _e1039 = cov_sky_col;
                            let _e1042 = cov_gnd_col;
                            local_40 = ((0.7f * _e1039) + (0.3f * _e1042));
                        } else {
                            let _e1045 = cov_gnd_col;
                            let _e1046 = cov_sky_col;
                            let _e1049 = cov_n;
                            let _e1050 = cov_up;
                            local_40 = mix(_e1045, _e1046, vec3((0.5f + (0.5f * dot(_e1049, _e1050)))));
                        }
                        let _e1057 = local_40;
                        let _e1060 = cov_day_bounce;
                        cov_hemi = (_e1057 * mix(1f, 1.24f, _e1060));
                        let _e1064 = cov_t;
                        let _e1066 = cov_sun_col;
                        let _e1069 = cov_day_bounce;
                        let _e1072 = cov_ndl;
                        let _e1074 = cov_shade;
                        let _e1076 = cov_hemi;
                        let _e1078 = cov_ao;
                        let _e1081 = draw;
                        cov_col = ((_e1064.xyz * (((((_e1066 * mix(1f, 1.36f, _e1069)) * _e1072) * _e1074) + _e1076) * _e1078)) * _e1081.up.w);
                        let _e1086 = flags;
                        if ((_e1086 & 393216u) == 393216u) {
                            {
                                let _e1097 = cov_up;
                                let _e1098 = cov_sun;
                                cov_sss_vis = smoothstep(0.02f, 0.22f, clamp(dot(_e1097, _e1098), 0f, 1f));
                                let _e1105 = cov_sss_vis;
                                if (_e1105 > 0.001f) {
                                    {
                                        let _e1108 = cov_view;
                                        let _e1109 = cov_sun;
                                        cbsd = clamp(dot(_e1108, -(_e1109)), 0f, 1f);
                                        let _e1116 = cbsd;
                                        cbs = pow(_e1116, 1.8f);
                                        let _e1120 = cov_n;
                                        let _e1122 = cov_sun;
                                        crw = clamp(((dot(-(_e1120), _e1122) * 0.5f) + 0.5f), 0f, 1f);
                                        let _e1132 = cov_col;
                                        let _e1133 = cov_t;
                                        let _e1140 = cov_sun_col;
                                        let _e1142 = cbs;
                                        let _e1145 = crw;
                                        let _e1152 = cov_shade;
                                        let _e1156 = cov_sss_vis;
                                        let _e1159 = cov_ao;
                                        let _e1161 = draw;
                                        cov_col = (_e1132 + (((((((_e1133.xyz * vec3<f32>(1.26f, 1.08f, 0.74f)) * _e1140) * ((_e1142 * 0.62f) + (_e1145 * 0.38f))) * mix(0.5f, 1f, _e1152)) * (0.72f * _e1156)) * _e1159) * _e1161.up.w));
                                    }
                                }
                            }
                        }
                        let _e1169 = cov_eye_dist;
                        if ((!(kEnvProbe) && !(kWorldDayOnly)) && (_e1169 < 42f)) {
                            {
                                let _e1173 = headlights;
                                chl_count = min(i32((_e1173.count_night.x + 0.5f)), 2i);
                                let _e1182 = headlights;
                                chl_night = _e1182.count_night.y;
                                let _e1186 = chl_count;
                                let _e1189 = chl_night;
                                if ((_e1186 > 0i) && (_e1189 > 0.02f)) {
                                    {
                                        loop {
                                            let _e1198 = i_4;
                                            let _e1199 = chl_count;
                                            if !((_e1198 < _e1199)) {
                                                break;
                                            }
                                            {
                                                let _e1205 = i_4;
                                                let _e1208 = headlights.beams[_e1205];
                                                origin = _e1208.origin_range.xyz;
                                                let _e1212 = i_4;
                                                let _e1215 = headlights.beams[_e1212];
                                                range = _e1215.origin_range.w;
                                                let _e1219 = v_position_1;
                                                let _e1220 = origin;
                                                to_p = (_e1219 - _e1220);
                                                let _e1223 = to_p;
                                                let _e1224 = to_p;
                                                d2_ = dot(_e1223, _e1224);
                                                let _e1227 = d2_;
                                                let _e1228 = range;
                                                let _e1229 = range;
                                                let _e1232 = d2_;
                                                if ((_e1227 >= (_e1228 * _e1229)) || (_e1232 < 0.04f)) {
                                                    continue;
                                                }
                                                let _e1236 = to_p;
                                                let _e1237 = i_4;
                                                let _e1240 = headlights.beams[_e1237];
                                                if (dot(_e1236, _e1240.dir_power.xyz) <= 0.15f) {
                                                    continue;
                                                }
                                                let _e1246 = i_4;
                                                let _e1249 = headlights.beams[_e1246];
                                                let _e1251 = v_position_1;
                                                c_11 = (_e1249.proj * vec4<f32>(_e1251.x, _e1251.y, _e1251.z, 1f));
                                                let _e1259 = c_11;
                                                if (_e1259.w <= 0.05f) {
                                                    continue;
                                                }
                                                let _e1263 = c_11;
                                                let _e1265 = c_11;
                                                buv = (((_e1263.xy / vec2(_e1265.w)) * 0.5f) + vec2(0.5f));
                                                let _e1275 = buv;
                                                let _e1279 = buv;
                                                let _e1284 = buv;
                                                let _e1289 = buv;
                                                if ((((_e1275.x <= 0f) || (_e1279.x >= 1f)) || (_e1284.y <= 0f)) || (_e1289.y >= 1f)) {
                                                    continue;
                                                }
                                                let _e1294 = buv;
                                                let _e1295 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e1294);
                                                ck = _e1295;
                                                let _e1297 = ck;
                                                let _e1299 = ck;
                                                let _e1302 = ck;
                                                let _e1305 = ck;
                                                pat = (max(max(_e1297.x, _e1299.y), _e1302.z) * max(_e1305.w, 0.25f));
                                                let _e1311 = d2_;
                                                dist = sqrt(_e1311);
                                                let _e1315 = dist;
                                                let _e1316 = range;
                                                att = pow(clamp((1f - (_e1315 / _e1316)), 0f, 1f), 1.65f);
                                                let _e1327 = buv;
                                                let _e1334 = buv;
                                                let _e1342 = buv;
                                                let _e1350 = buv;
                                                edge = (((smoothstep(0f, 0.22f, f32(_e1327.x)) * (1f - smoothstep(0.78f, 1f, f32(_e1334.x)))) * smoothstep(0f, 0.16f, f32(_e1342.y))) * (1f - smoothstep(0.84f, 1f, f32(_e1350.y))));
                                                let _e1357 = cov_n;
                                                let _e1358 = to_p;
                                                let _e1360 = dist;
                                                nl_hl = dot(_e1357, vec3<f32>((-(_e1358) / vec3(_e1360))));
                                                let _e1369 = nl_hl;
                                                let _e1373 = nl_hl;
                                                facing = (smoothstep(-0.05f, 0.04f, _e1369) * mix(0.28f, 1f, clamp(_e1373, 0f, 1f)));
                                                let _e1380 = chl_sum;
                                                let _e1381 = i_4;
                                                let _e1384 = headlights.beams[_e1381];
                                                let _e1392 = pat;
                                                let _e1394 = att;
                                                let _e1396 = edge;
                                                let _e1398 = facing;
                                                let _e1400 = i_4;
                                                let _e1403 = headlights.beams[_e1400];
                                                chl_sum = (_e1380 + ((((((_e1384.color.xyz * vec3<f32>(1f, 0.97f, 0.9f)) * _e1392) * _e1394) * _e1396) * _e1398) * _e1403.dir_power.w));
                                            }
                                            continuing {
                                                let _e1202 = i_4;
                                                i_4 = (_e1202 + 1i);
                                            }
                                        }
                                        let _e1408 = chl_sum;
                                        let _e1411 = chl_sum;
                                        chl_sum = (_e1408 / (vec3(1f) + (_e1411 * 0.22f)));
                                        let _e1416 = cov_col;
                                        let _e1417 = cov_t;
                                        let _e1419 = chl_sum;
                                        let _e1421 = chl_night;
                                        let _e1423 = draw;
                                        cov_col = (_e1416 + (((_e1417.xyz * _e1419) * _e1421) * _e1423.up.w));
                                    }
                                }
                            }
                        }
                        let _e1428 = flags;
                        if ((_e1428 & kFlagEmissiveMap) != 0u) {
                            {
                                let _e1432 = draw;
                                let _e1435 = draw;
                                em_f = clamp(((_e1432.params.z - floor((_e1435.params.z + 0.01f))) / 0.45f), 0f, 1f);
                                let _e1448 = v_emissive_thresh_1;
                                let _e1451 = v_emissive_thresh_1;
                                let _e1454 = frame;
                                let _e1458 = em_f;
                                em_g = max(smoothstep((_e1448 - 0.04f), (_e1451 + 0.04f), _e1454.sky_color.w), _e1458);
                                let _e1461 = em_g;
                                if (_e1461 > 0.002f) {
                                    {
                                        let _e1464 = v_uv0_1;
                                        let _e1465 = draw;
                                        em_uv = (_e1464 * _e1465.tint.xy);
                                        let _e1470 = flags;
                                        if ((_e1470 & kFlagLightMap) != 0u) {
                                            let _e1474 = em_uv;
                                            let _e1475 = textureSample(layer_c_tex, layer_c_smp, _e1474);
                                            local_41 = _e1475.xyz;
                                        } else {
                                            let _e1477 = em_uv;
                                            let _e1478 = textureSample(light_map_tex, light_map_smp, _e1477);
                                            local_41 = _e1478.xyz;
                                        }
                                        let _e1481 = local_41;
                                        em = _e1481;
                                        let _e1483 = cov_col;
                                        let _e1484 = em;
                                        let _e1485 = em_g;
                                        let _e1489 = draw;
                                        cov_col = (_e1483 + (((_e1484 * _e1485) * 1.6f) * _e1489.up.w));
                                    }
                                }
                            }
                        }
                        let _e1494 = cov_col;
                        let _e1495 = cov_eye_dist;
                        let _e1496 = cov_view;
                        let _e1498 = cov_up;
                        let _e1499 = cov_sun;
                        let _e1500 = apply_haze_dir(_e1494, _e1495, -(_e1496), _e1498, _e1499);
                        cov_col = _e1500;
                        let _e1501 = cov_col;
                        let _e1502 = out_rgb(_e1501);
                        let _e1503 = early_a2c_alpha;
                        out_color = vec4<f32>(_e1502.x, _e1502.y, _e1502.z, _e1503);
                        return;
                    }
                } else {
                    {
                        let _e1510 = flags;
                        if ((kWorldPassMode != 2i) && ((_e1510 & kFlagUnlitVertexColor) != 0u)) {
                            {
                                let _e1515 = flags;
                                if ((_e1515 & kFlagTextured) != 0u) {
                                    {
                                        let _e1519 = draw;
                                        up_led = normalize(_e1519.up.xyz);
                                        let _e1524 = draw;
                                        sun_led = normalize(_e1524.sun.xyz);
                                        let _e1529 = frame;
                                        t_led = max(_e1529.env_basis_x.w, 0f);
                                        let _e1535 = draw;
                                        mask_rep = clamp(_e1535.tint.z, 4f, 128f);
                                        let _e1542 = v_uv0_1;
                                        anim_uv = _e1542;
                                        let _e1546 = draw;
                                        if (_e1546.tint.w < 1.5f) {
                                            {
                                                let _e1555 = t_led;
                                                if (_e1555 < 1.5f) {
                                                    {
                                                        row_idx = 0i;
                                                        let _e1561 = t_led;
                                                        beat = (1f + (0.3f * exp((-(fract((_e1561 / 1.5f))) * 4f))));
                                                    }
                                                } else {
                                                    let _e1571 = t_led;
                                                    if (_e1571 < 3f) {
                                                        {
                                                            row_idx = 1i;
                                                            let _e1577 = t_led;
                                                            beat = (1f + (0.3f * exp((-(fract(((_e1577 - 1.5f) / 1.5f))) * 4f))));
                                                        }
                                                    } else {
                                                        let _e1589 = t_led;
                                                        if (_e1589 < 4f) {
                                                            {
                                                                row_idx = 2i;
                                                                let _e1595 = t_led;
                                                                beat = (1.05f + (0.38f * exp((-(fract(_e1595)) * 4.5f))));
                                                            }
                                                        } else {
                                                            let _e1603 = t_led;
                                                            if (_e1603 < 5f) {
                                                                {
                                                                    row_idx = 3i;
                                                                    let _e1609 = t_led;
                                                                    beat = (1.1f + (0.42f * exp((-(fract(_e1609)) * 4.5f))));
                                                                }
                                                            } else {
                                                                let _e1617 = t_led;
                                                                if (_e1617 < 6f) {
                                                                    {
                                                                        row_idx = 4i;
                                                                        let _e1623 = t_led;
                                                                        beat = (1.15f + (0.48f * exp((-(fract(_e1623)) * 4.5f))));
                                                                    }
                                                                } else {
                                                                    let _e1631 = t_led;
                                                                    if (_e1631 < 10.5f) {
                                                                        {
                                                                            let _e1635 = t_led;
                                                                            row_idx = (5i + i32(floor((fract((_e1635 * 2.5f)) * 2f))));
                                                                            let _e1646 = t_led;
                                                                            beat = (1.25f + (0.3f * sin((_e1646 * 15.707963f))));
                                                                        }
                                                                    } else {
                                                                        {
                                                                            row_idx = 7i;
                                                                            let _e1655 = t_led;
                                                                            beat = (0.95f + (0.08f * sin((_e1655 * 2.2f))));
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e1661 = v_uv0_1;
                                                let _e1663 = v_uv0_1;
                                                let _e1665 = row_idx;
                                                anim_uv = vec2<f32>(_e1661.x, fract((_e1663.y + (f32(_e1665) * 0.125f))));
                                                let _e1673 = beat;
                                                emissive_boost = (1.55f * _e1673);
                                            }
                                        } else {
                                            {
                                                let _e1675 = t_led;
                                                let _e1678 = floor((_e1675 * 0.75f));
                                                frame_idx = i32((_e1678 - (floor((_e1678 / 16f)) * 16f)));
                                                let _e1686 = frame_idx;
                                                col_i = (_e1686 % 8i);
                                                let _e1690 = frame_idx;
                                                row_i = (_e1690 / 8i);
                                                let _e1694 = v_uv0_1;
                                                let _e1696 = col_i;
                                                let _e1702 = v_uv0_1;
                                                let _e1704 = row_i;
                                                anim_uv = vec2<f32>(fract((_e1694.x + (f32(_e1696) * 0.125f))), fract((_e1702.y + (f32(_e1704) * 0.5f))));
                                                emissive_boost = 1.3f;
                                            }
                                        }
                                        let _e1712 = anim_uv;
                                        let _e1713 = textureSample(albedo_tex, albedo_smp, _e1712);
                                        led_rgb = _e1713.xyz;
                                        let _e1716 = flags;
                                        if ((_e1716 & kFlagVertexBlend) != 0u) {
                                            {
                                                let _e1720 = v_uv0_1;
                                                let _e1721 = mask_rep;
                                                let _e1723 = textureSample(layer_b_tex, layer_b_smp, (_e1720 * _e1721));
                                                mask_rgb = _e1723.xyz;
                                                let _e1726 = mask_rgb;
                                                mask_luma = clamp(dot(_e1726, vec3(0.3333f)), 0f, 1f);
                                                let _e1734 = led_rgb;
                                                let _e1737 = mask_luma;
                                                led_rgb = (_e1734 * mix(0.62f, 1.18f, _e1737));
                                            }
                                        }
                                        let _e1740 = led_rgb;
                                        let _e1741 = emissive_boost;
                                        let _e1743 = draw;
                                        led_col = ((_e1740 * _e1741) * _e1743.up.w);
                                        let _e1748 = led_col;
                                        let _e1749 = v_position_1;
                                        let _e1750 = up_led;
                                        let _e1751 = sun_led;
                                        let _e1752 = apply_haze(_e1748, _e1749, _e1750, _e1751);
                                        led_col = _e1752;
                                        let _e1753 = led_col;
                                        let _e1754 = out_rgb(_e1753);
                                        if kLinearOut {
                                            local_42 = 0f;
                                        } else {
                                            local_42 = 1f;
                                        }
                                        let _e1758 = local_42;
                                        out_color = vec4<f32>(_e1754.x, _e1754.y, _e1754.z, _e1758);
                                        return;
                                    }
                                } else {
                                    let _e1763 = draw;
                                    if (_e1763.params.w > 1.5f) {
                                        {
                                            let _e1768 = v_colour_1;
                                            t_lo = clamp(((_e1768.x - 0.17255f) / 0.58039f), 0f, 1f);
                                            let _e1782 = t_lo;
                                            g_expected = (0.57647f + (0.06667f * _e1782));
                                            let _e1786 = g_expected;
                                            let _e1787 = v_colour_1;
                                            t_hi = clamp(((_e1786 - _e1787.y) / 0.4902f), 0f, 1f);
                                            let _e1799 = t_lo;
                                            let _e1800 = t_hi;
                                            u_heat = (0.5f * (_e1799 + _e1800));
                                            let _e1824 = srgb_green;
                                            let _e1825 = srgb_yellow;
                                            let _e1828 = u_heat;
                                            srgb_col = mix(_e1824, _e1825, vec3(smoothstep(0f, 0.48f, _e1828)));
                                            let _e1833 = srgb_col;
                                            let _e1834 = srgb_orange;
                                            let _e1837 = u_heat;
                                            srgb_col = mix(_e1833, _e1834, vec3(smoothstep(0.46f, 0.76f, _e1837)));
                                            let _e1841 = srgb_col;
                                            let _e1842 = srgb_red;
                                            let _e1845 = u_heat;
                                            srgb_col = mix(_e1841, _e1842, vec3(smoothstep(0.72f, 1f, _e1845)));
                                            let _e1853 = v_uv0_1;
                                            au = abs(_e1853.x);
                                            let _e1857 = v_uv0_1;
                                            let _e1859 = au;
                                            let _e1860 = kChevronSweep;
                                            chev_s = (_e1857.y + (_e1859 * _e1860));
                                            let _e1864 = chev_s;
                                            let _e1865 = kChevronPitch;
                                            cell_u = (_e1864 / _e1865);
                                            let _e1868 = cell_u;
                                            phase = f32(fract(_e1868));
                                            let _e1872 = cell_u;
                                            let _e1873 = fwidth(_e1872);
                                            aa_s = max(_e1873, 0.012f);
                                            let _e1877 = v_uv0_1;
                                            let _e1879 = fwidth(_e1877.x);
                                            aa_u = f32(max(_e1879, 0.014f));
                                            let _e1886 = aa_u;
                                            let _e1889 = aa_u;
                                            let _e1891 = au;
                                            lat_ribbon = (1f - smoothstep((0.6f - _e1886), (0.96f + _e1889), _e1891));
                                            let _e1898 = au;
                                            spine_soft = (1f - smoothstep(0f, 0.72f, _e1898));
                                            let _e1903 = aa_u;
                                            let _e1906 = au;
                                            let _e1911 = aa_u;
                                            let _e1913 = au;
                                            edge_frame = (smoothstep((0.76f - _e1903), 0.88f, _e1906) * (1f - smoothstep(0.9f, (0.98f + _e1911), _e1913)));
                                            let _e1918 = au;
                                            wing_taper = (_e1918 * 0.055f);
                                            let _e1923 = wing_taper;
                                            let _e1925 = aa_s;
                                            let _e1930 = wing_taper;
                                            let _e1932 = aa_s;
                                            let _e1936 = phase;
                                            back_edge = smoothstep(((0.46f + _e1923) - (_e1925 * 0.85f)), ((0.51f + _e1930) + (_e1932 * 0.85f)), _e1936);
                                            let _e1941 = aa_s;
                                            let _e1946 = aa_s;
                                            let _e1950 = phase;
                                            front_edge = (1f - smoothstep((0.84f - (_e1941 * 0.85f)), (0.89f + (_e1946 * 0.85f)), _e1950));
                                            let _e1954 = back_edge;
                                            let _e1955 = front_edge;
                                            chev_raw = (_e1954 * _e1955);
                                            let _e1960 = aa_s;
                                            far_filter = smoothstep(0.18f, 0.48f, _e1960);
                                            let _e1963 = chev_raw;
                                            let _e1965 = far_filter;
                                            chev_mask = mix(_e1963, 0.38f, _e1965);
                                            let _e1970 = aa_u;
                                            let _e1973 = aa_u;
                                            let _e1975 = au;
                                            chev_lat = (1f - smoothstep((0.74f - _e1970), (0.94f + _e1973), _e1975));
                                            let _e1979 = chev_mask;
                                            let _e1980 = chev_lat;
                                            chev = (_e1979 * _e1980);
                                            let _e1985 = phase;
                                            let _e1987 = front_edge;
                                            let _e1990 = far_filter;
                                            let _e1993 = chev_lat;
                                            lead_rim = (((smoothstep(0.68f, 0.85f, _e1985) * _e1987) * (1f - _e1990)) * _e1993);
                                            let _e1996 = lead_rim;
                                            let _e1999 = chev;
                                            let _e2003 = spine_soft;
                                            highlight = clamp((((_e1996 * 0.42f) + (_e1999 * 0.18f)) + (_e2003 * 0.1f)), 0f, 0.55f);
                                            let _e2011 = srgb_col;
                                            let _e2012 = srgb_col;
                                            let _e2021 = highlight;
                                            srgb_lit = mix(_e2011, min((_e2012 + vec3<f32>(0.18f, 0.18f, 0.16f)), vec3(1f)), vec3(_e2021));
                                            let _e2025 = srgb_lit;
                                            let _e2028 = edge_frame;
                                            srgb_lit = (_e2025 * (1f - (0.35f * _e2028)));
                                            let _e2032 = srgb_lit;
                                            lin_col = pow(max(_e2032, vec3(0f)), vec3(2.2f));
                                            let _e2040 = frame;
                                            night_k = clamp(_e2040.sky_color.w, 0f, 1f);
                                            let _e2049 = night_k;
                                            tod_gain = mix(2.15f, 0.92f, _e2049);
                                            let _e2056 = u_heat;
                                            brake_presence = mix(1f, 1.18f, smoothstep(0.45f, 0.9f, _e2056));
                                            let _e2060 = lat_ribbon;
                                            let _e2063 = spine_soft;
                                            let _e2067 = edge_frame;
                                            ribbon_a = ((_e2060 * (0.34f + (0.12f * _e2063))) + (_e2067 * 0.22f));
                                            let _e2072 = chev;
                                            chev_a = (_e2072 * 0.56f);
                                            let _e2076 = ribbon_a;
                                            let _e2077 = chev_a;
                                            let _e2079 = brake_presence;
                                            shape_a = clamp(((_e2076 + _e2077) * _e2079), 0f, 0.9f);
                                            let _e2085 = shape_a;
                                            let _e2086 = v_colour_1;
                                            a_3 = (_e2085 * _e2086.w);
                                            let _e2090 = a_3;
                                            if (_e2090 > 0.004f) {
                                                let _e2093 = lin_col;
                                                let _e2094 = draw;
                                                let _e2098 = tod_gain;
                                                let _e2100 = out_rgb(((_e2093 * _e2094.up.w) * _e2098));
                                                local_43 = _e2100;
                                            } else {
                                                local_43 = vec3(0f);
                                            }
                                            let _e2104 = local_43;
                                            encoded = _e2104;
                                            let _e2106 = encoded;
                                            let _e2107 = a_3;
                                            let _e2108 = (_e2106 * _e2107);
                                            let _e2109 = a_3;
                                            out_color = vec4<f32>(_e2108.x, _e2108.y, _e2108.z, _e2109);
                                            return;
                                        }
                                    } else {
                                        {
                                            let _e2114 = v_colour_1;
                                            c_12 = pow(_e2114.xyz, vec3(2.2f));
                                            let _e2120 = c_12;
                                            let _e2121 = draw;
                                            let _e2125 = out_rgb((_e2120 * _e2121.up.w));
                                            encoded_1 = _e2125;
                                            let _e2127 = v_colour_1;
                                            a_4 = _e2127.w;
                                            let _e2130 = encoded_1;
                                            let _e2131 = a_4;
                                            let _e2132 = (_e2130 * _e2131);
                                            let _e2133 = a_4;
                                            out_color = vec4<f32>(_e2132.x, _e2132.y, _e2132.z, _e2133);
                                            return;
                                        }
                                    }
                                }
                            }
                        } else {
                            {
                                let _e2138 = draw;
                                up_10 = normalize(_e2138.up.xyz);
                                let _e2143 = draw;
                                sun_8 = normalize(_e2143.sun.xyz);
                                let _e2148 = frame;
                                let _e2151 = v_position_1;
                                to_eye = (_e2148.eye.xyz - _e2151);
                                let _e2154 = to_eye;
                                eye_dist = length(_e2154);
                                let _e2157 = to_eye;
                                let _e2158 = eye_dist;
                                view = vec3<f32>((_e2157 / vec3(max(_e2158, 0.0001f))));
                                let _e2166 = v_normal_1;
                                let _e2167 = v_normal_1;
                                if (dot(_e2166, _e2167) > 0.00000001f) {
                                    {
                                        let _e2171 = v_normal_1;
                                        n_geom = normalize(_e2171);
                                    }
                                } else {
                                    {
                                        let _e2173 = dp1_quad;
                                        let _e2174 = dp2_quad;
                                        fn_ = cross(_e2173, _e2174);
                                        let _e2177 = fn_;
                                        let _e2178 = fn_;
                                        if (dot(_e2177, _e2178) > 0.0000000001f) {
                                            let _e2182 = fn_;
                                            local_44 = vec3<f32>(normalize(_e2182));
                                        } else {
                                            let _e2185 = up_10;
                                            local_44 = _e2185;
                                        }
                                        let _e2187 = local_44;
                                        n_geom = _e2187;
                                    }
                                }
                                let _e2188 = blend_2;
                                let _e2190 = flags;
                                let _e2195 = flags;
                                let _e2200 = n_geom;
                                let _e2201 = view;
                                if ((((_e2188 == kCoverage) || ((_e2190 & kFlagAnimFlag) != 0u)) && ((_e2195 & kFlagBillboard) == 0u)) && (dot(_e2200, _e2201) < 0f)) {
                                    {
                                        let _e2206 = n_geom;
                                        n_geom = -(_e2206);
                                    }
                                }
                                let _e2208 = frame;
                                if (_e2208.sun_color.w >= 0f) {
                                    let _e2213 = frame;
                                    local_45 = _e2213.sun_color.xyz;
                                } else {
                                    local_45 = kSunColour;
                                }
                                let _e2217 = local_45;
                                sun_col = _e2217;
                                let _e2219 = frame;
                                if (_e2219.sun_color.w >= 0f) {
                                    let _e2224 = frame;
                                    local_46 = _e2224.sky_color.xyz;
                                } else {
                                    local_46 = kSkyColour;
                                }
                                let _e2228 = local_46;
                                sky_col = _e2228;
                                let _e2230 = frame;
                                if (_e2230.sun_color.w >= 0f) {
                                    let _e2235 = frame;
                                    local_47 = _e2235.ground_color.xyz;
                                } else {
                                    local_47 = kGroundColour;
                                }
                                let _e2239 = local_47;
                                gnd_col = _e2239;
                                let _e2241 = frame;
                                if (_e2241.sun_color.w >= 0f) {
                                    let _e2246 = frame;
                                    local_48 = clamp(_e2246.sun_color.w, 0f, 1f);
                                } else {
                                    let _e2252 = frame;
                                    local_48 = clamp(_e2252.shadow.z, 0f, 1f);
                                }
                                let _e2259 = local_48;
                                shadow_scale = _e2259;
                                let _e2263 = flags;
                                if ((kWorldPassMode == 3i) && ((_e2263 & kFlagWater) != 0u)) {
                                    {
                                        let _e2268 = frame;
                                        t_sec = _e2268.env_basis_x.w;
                                        let _e2272 = v_uv2_1;
                                        wp = _e2272;
                                        let _e2274 = frame;
                                        t_x = normalize(_e2274.env_basis_x.xyz);
                                        let _e2279 = frame;
                                        t_z = normalize(_e2279.env_basis_z.xyz);
                                        let _e2284 = t_x;
                                        let _e2285 = n_geom;
                                        let _e2286 = t_x;
                                        let _e2287 = n_geom;
                                        t_proj = (_e2284 - (_e2285 * dot(_e2286, _e2287)));
                                        let _e2292 = t_proj;
                                        let _e2293 = t_proj;
                                        if (dot(_e2292, _e2293) > 0.0001f) {
                                            let _e2297 = t_proj;
                                            local_49 = normalize(_e2297);
                                        } else {
                                            let _e2299 = t_z;
                                            local_49 = _e2299;
                                        }
                                        let _e2301 = local_49;
                                        t_hat = _e2301;
                                        let _e2303 = n_geom;
                                        let _e2304 = t_hat;
                                        b_hat = normalize(cross(_e2303, _e2304));
                                        let _e2308 = uv0_dx_quad;
                                        let _e2310 = uv0_dy_quad;
                                        has_authored_flow_uv = ((length(_e2308) + length(_e2310)) > 0.00001f);
                                        let _e2316 = n_geom;
                                        nw = _e2316;
                                        let _e2318 = flags;
                                        if ((_e2318 & kFlagNormalMap) != 0u) {
                                            {
                                                let _e2324 = has_authored_flow_uv;
                                                if _e2324 {
                                                    {
                                                        let _e2325 = v_uv0_1;
                                                        let _e2328 = t_sec;
                                                        wuv_a = ((_e2325 * 50f) + (_e2328 * vec2<f32>(0.1f, 0.01f)));
                                                        let _e2334 = v_uv0_1;
                                                        let _e2337 = t_sec;
                                                        wuv_b = ((_e2334 * 30f) + (_e2337 * vec2<f32>(0.1f, 0.015f)));
                                                    }
                                                } else {
                                                    {
                                                        let _e2343 = wp;
                                                        let _e2346 = t_sec;
                                                        wuv_a = ((_e2343 * 0.145f) + (_e2346 * vec2<f32>(0.1f, 0.01f)));
                                                        let _e2352 = wp;
                                                        let _e2355 = t_sec;
                                                        wuv_b = ((_e2352 * 0.09f) + (_e2355 * vec2<f32>(0.1f, 0.015f)));
                                                    }
                                                }
                                                let _e2361 = wuv_a;
                                                let _e2362 = textureSample(normal_map_tex, normal_map_smp, _e2361);
                                                na = _e2362.xy;
                                                let _e2365 = flags;
                                                if ((_e2365 & kFlagWaterNormalB) != 0u) {
                                                    let _e2369 = wuv_b;
                                                    let _e2370 = textureSample(layer_b_tex, layer_b_smp, _e2369);
                                                    local_50 = _e2370.xy;
                                                } else {
                                                    let _e2372 = wuv_b;
                                                    let _e2373 = textureSample(normal_map_tex, normal_map_smp, _e2372);
                                                    local_50 = _e2373.xy;
                                                }
                                                let _e2376 = local_50;
                                                nb = _e2376;
                                                let _e2378 = nb;
                                                let _e2379 = na;
                                                let _e2380 = water_overlay(_e2378, _e2379);
                                                nm = _e2380;
                                                let _e2383 = nm;
                                                t_xy = ((2f * _e2383) - vec2(1f));
                                                let _e2390 = t_xy;
                                                let _e2391 = t_xy;
                                                t_zn = sqrt(max((1f - dot(_e2390, _e2391)), 0f));
                                                let _e2398 = t_hat;
                                                let _e2400 = t_xy;
                                                let _e2403 = b_hat;
                                                let _e2404 = t_xy;
                                                let _e2408 = n_geom;
                                                let _e2409 = t_zn;
                                                n_ts = normalize((((-(_e2398) * _e2400.x) + (_e2403 * _e2404.y)) + (_e2408 * _e2409)));
                                                let _e2414 = n_geom;
                                                let _e2415 = n_ts;
                                                nw = normalize(mix(_e2414, _e2415, vec3(0.1f)));
                                            }
                                        } else {
                                            {
                                                let _e2420 = wp;
                                                let _e2425 = t_sec;
                                                s0_ = (dot(_e2420, vec2<f32>(0.82f, 0.28f)) - (_e2425 * 1.25f));
                                                let _e2430 = wp;
                                                let _e2436 = t_sec;
                                                s1_ = (dot(_e2430, vec2<f32>(-0.44f, 1.18f)) - (_e2436 * 1.65f));
                                                let _e2442 = s0_;
                                                let _e2448 = s1_;
                                                let _e2455 = s0_;
                                                let _e2461 = s1_;
                                                grad = vec2<f32>((((0.82f * cos(_e2442)) * 0.08f) - ((0.44f * cos(_e2448)) * 0.06f)), (((0.28f * cos(_e2455)) * 0.08f) + ((1.18f * cos(_e2461)) * 0.06f)));
                                                let _e2469 = n_geom;
                                                let _e2470 = t_hat;
                                                let _e2471 = grad;
                                                let _e2474 = b_hat;
                                                let _e2475 = grad;
                                                nw = normalize((_e2469 + ((_e2470 * _e2471.x) + (_e2474 * _e2475.y))));
                                            }
                                        }
                                        let _e2483 = view;
                                        let _e2484 = nw;
                                        fresnel = clamp((0.6f * (1f - abs(dot(_e2483, _e2484)))), 0f, 1f);
                                        let _e2493 = view;
                                        let _e2495 = nw;
                                        r_dir = reflect(-(_e2493), _e2495);
                                        let _e2498 = r_dir;
                                        let _e2499 = up_10;
                                        r_up = dot(_e2498, _e2499);
                                        let _e2502 = r_up;
                                        if (_e2502 < 0.02f) {
                                            {
                                                let _e2505 = r_dir;
                                                let _e2506 = up_10;
                                                let _e2508 = r_up;
                                                r_dir = normalize((_e2505 + (_e2506 * (0.02f - _e2508))));
                                            }
                                        }
                                        let _e2513 = frame;
                                        if (_e2513.shadow_far_bias.z > 0.5f) {
                                            let _e2518 = r_dir;
                                            let _e2519 = render_to_game_dir(_e2518);
                                            let _e2521 = textureSampleLevel(environment_tex, environment_smp, _e2519, 0.25f);
                                            let _e2524 = sanitize_hdr(_e2521.xyz, 32f);
                                            local_51 = _e2524;
                                        } else {
                                            let _e2525 = r_dir;
                                            let _e2526 = up_10;
                                            let _e2527 = sun_8;
                                            let _e2528 = sky_colour(_e2525, _e2526, _e2527);
                                            let _e2530 = sanitize_hdr(_e2528, 32f);
                                            local_51 = _e2530;
                                        }
                                        let _e2532 = local_51;
                                        refl = _e2532;
                                        let _e2535 = sky_col;
                                        let _e2538 = gnd_col;
                                        amb_w = ((0.7f * _e2535) + (0.3f * _e2538));
                                        let _e2542 = amb_w;
                                        let _e2543 = sun_col;
                                        e_lit = clamp((_e2542 + _e2543), vec3(0f), vec3(1f));
                                        let _e2559 = fresnel;
                                        c_body = mix(vec3<f32>(0.00121f, 0.00121f, 0.00182f), vec3<f32>(0.04971f, 0.05448f, 0.0648f), vec3(_e2559));
                                        let _e2563 = e_lit;
                                        let _e2564 = c_body;
                                        let _e2565 = refl;
                                        let _e2566 = fresnel;
                                        c_base = (_e2563 * (_e2564 + ((_e2565 * _e2566) * 0.9f)));
                                        let _e2576 = up_10;
                                        let _e2577 = sun_8;
                                        sun_above = smoothstep(-0.04f, 0.14f, dot(_e2576, _e2577));
                                        let _e2581 = view;
                                        let _e2582 = sun_8;
                                        let _e2583 = safe_half_vec(_e2581, _e2582);
                                        h_w = _e2583;
                                        let _e2585 = nw;
                                        let _e2586 = h_w;
                                        nh_3 = clamp(dot(_e2585, _e2586), 0f, 1f);
                                        let _e2592 = shadow_scale;
                                        if (_e2592 > 0.001f) {
                                            let _e2596 = v_position_1;
                                            let _e2597 = n_geom;
                                            let _e2598 = sun_shadow_pcf(_e2596, _e2597);
                                            let _e2599 = shadow_scale;
                                            local_52 = mix(1f, _e2598, _e2599);
                                        } else {
                                            local_52 = 1f;
                                        }
                                        let _e2603 = local_52;
                                        shade_w = _e2603;
                                        let _e2605 = sun_col;
                                        let _e2606 = nh_3;
                                        let _e2608 = safe_spec_pow_hp(_e2606, 1300f);
                                        let _e2612 = fresnel;
                                        let _e2617 = shade_w;
                                        let _e2619 = sun_above;
                                        spec_col = ((((_e2605 * f32(_e2608)) * ((0.2f * _e2612) * 8f)) * _e2617) * _e2619);
                                        let _e2622 = c_base;
                                        let _e2623 = spec_col;
                                        w_col = (_e2622 + _e2623);
                                        if kMobileFast {
                                            local_53 = 4i;
                                        } else {
                                            local_53 = 24i;
                                        }
                                        let _e2629 = local_53;
                                        hl_cap_w = _e2629;
                                        let _e2631 = headlights;
                                        let _e2637 = hl_cap_w;
                                        hl_count_w = min(i32((_e2631.count_night.x + 0.5f)), _e2637);
                                        let _e2640 = headlights;
                                        hl_night_w = _e2640.count_night.y;
                                        let _e2645 = hl_count_w;
                                        let _e2649 = hl_night_w;
                                        if kMobileFast {
                                            local_54 = 0.02f;
                                        } else {
                                            local_54 = 0.004f;
                                        }
                                        let _e2653 = local_54;
                                        let _e2657 = eye_dist;
                                        if (((!(kEnvProbe) && (_e2645 > 0i)) && (_e2649 > _e2653)) && (!(kMobileFast) || (_e2657 < 110f))) {
                                            {
                                                loop {
                                                    let _e2667 = i_5;
                                                    let _e2668 = hl_count_w;
                                                    if !((_e2667 < _e2668)) {
                                                        break;
                                                    }
                                                    {
                                                        let _e2674 = i_5;
                                                        let _e2677 = headlights.beams[_e2674];
                                                        origin_1 = _e2677.origin_range.xyz;
                                                        let _e2681 = i_5;
                                                        let _e2684 = headlights.beams[_e2681];
                                                        range_1 = _e2684.origin_range.w;
                                                        let _e2688 = v_position_1;
                                                        let _e2689 = origin_1;
                                                        to_p_1 = (_e2688 - _e2689);
                                                        let _e2692 = to_p_1;
                                                        let _e2693 = to_p_1;
                                                        d2_1 = dot(_e2692, _e2693);
                                                        let _e2696 = d2_1;
                                                        let _e2697 = range_1;
                                                        let _e2698 = range_1;
                                                        let _e2701 = d2_1;
                                                        if ((_e2696 >= (_e2697 * _e2698)) || (_e2701 < 0.04f)) {
                                                            continue;
                                                        }
                                                        let _e2705 = i_5;
                                                        let _e2708 = headlights.beams[_e2705];
                                                        bdir = _e2708.dir_power.xyz;
                                                        let _e2712 = to_p_1;
                                                        let _e2713 = bdir;
                                                        if (dot(_e2712, _e2713) <= 0.15f) {
                                                            continue;
                                                        }
                                                        let _e2717 = i_5;
                                                        let _e2720 = headlights.beams[_e2717];
                                                        let _e2722 = v_position_1;
                                                        c_13 = (_e2720.proj * vec4<f32>(_e2722.x, _e2722.y, _e2722.z, 1f));
                                                        let _e2730 = c_13;
                                                        if (_e2730.w <= 0.05f) {
                                                            continue;
                                                        }
                                                        let _e2734 = c_13;
                                                        let _e2736 = c_13;
                                                        buv_1 = (((_e2734.xy / vec2(_e2736.w)) * 0.5f) + vec2(0.5f));
                                                        let _e2746 = buv_1;
                                                        let _e2750 = buv_1;
                                                        let _e2755 = buv_1;
                                                        let _e2760 = buv_1;
                                                        if ((((_e2746.x <= 0f) || (_e2750.x >= 1f)) || (_e2755.y <= 0f)) || (_e2760.y >= 1f)) {
                                                            continue;
                                                        }
                                                        let _e2765 = buv_1;
                                                        let _e2766 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e2765);
                                                        ck_1 = _e2766;
                                                        let _e2768 = ck_1;
                                                        let _e2770 = ck_1;
                                                        let _e2773 = ck_1;
                                                        let _e2776 = ck_1;
                                                        pattern = (max(max(_e2768.x, _e2770.y), _e2773.z) * max(_e2776.w, 0.25f));
                                                        let _e2782 = d2_1;
                                                        dist_1 = sqrt(_e2782);
                                                        let _e2786 = dist_1;
                                                        let _e2787 = range_1;
                                                        att_1 = pow(clamp((1f - (_e2786 / _e2787)), 0f, 1f), 1.35f);
                                                        let _e2798 = buv_1;
                                                        let _e2804 = buv_1;
                                                        let _e2811 = buv_1;
                                                        let _e2818 = buv_1;
                                                        edge_1 = (((smoothstep(0f, 0.08f, _e2798.x) * (1f - smoothstep(0.92f, 1f, _e2804.x))) * smoothstep(0f, 0.08f, _e2811.y)) * (1f - smoothstep(0.92f, 1f, _e2818.y)));
                                                        let _e2824 = to_p_1;
                                                        let _e2826 = dist_1;
                                                        l_w = vec3<f32>((-(_e2824) / vec3(_e2826)));
                                                        let _e2831 = nw;
                                                        let _e2832 = l_w;
                                                        nl_hl_1 = max(dot(_e2831, _e2832), 0f);
                                                        let _e2840 = n_geom;
                                                        let _e2841 = l_w;
                                                        let _e2846 = nl_hl_1;
                                                        facing_1 = (smoothstep(-0.05f, 0.02f, dot(_e2840, _e2841)) * mix(0.28f, 1f, _e2846));
                                                        let _e2850 = view;
                                                        let _e2851 = l_w;
                                                        let _e2852 = safe_half_vec(_e2850, _e2851);
                                                        h_hl = _e2852;
                                                        let _e2854 = nw;
                                                        let _e2855 = h_hl;
                                                        let _e2858 = safe_spec_pow(dot(_e2854, _e2855), 48f);
                                                        spec_hl = (f32(_e2858) * 0.65f);
                                                        let _e2863 = i_5;
                                                        let _e2866 = headlights.beams[_e2863];
                                                        let _e2869 = pattern;
                                                        let _e2870 = att_1;
                                                        let _e2872 = edge_1;
                                                        let _e2874 = i_5;
                                                        let _e2877 = headlights.beams[_e2874];
                                                        beam_c = (_e2866.color.xyz * (((_e2869 * _e2870) * _e2872) * _e2877.dir_power.w));
                                                        let _e2883 = hl_w_sum;
                                                        let _e2884 = beam_c;
                                                        let _e2889 = facing_1;
                                                        let _e2891 = spec_hl;
                                                        let _e2895 = fresnel;
                                                        hl_w_sum = (_e2883 + (_e2884 * ((vec3<f32>(0.08f, 0.14f, 0.15f) * _e2889) + (vec3(_e2891) * (0.35f + (0.65f * _e2895))))));
                                                    }
                                                    continuing {
                                                        let _e2671 = i_5;
                                                        i_5 = (_e2671 + 1i);
                                                    }
                                                }
                                                let _e2902 = w_col;
                                                let _e2903 = hl_w_sum;
                                                let _e2904 = hl_night_w;
                                                w_col = (_e2902 + (_e2903 * _e2904));
                                            }
                                        }
                                        let _e2907 = w_col;
                                        let _e2908 = draw;
                                        w_col = (_e2907 * _e2908.up.w);
                                        let _e2912 = w_col;
                                        let _e2913 = v_position_1;
                                        let _e2914 = up_10;
                                        let _e2915 = sun_8;
                                        let _e2916 = apply_haze(_e2912, _e2913, _e2914, _e2915);
                                        w_col = _e2916;
                                        let _e2917 = w_col;
                                        let _e2918 = out_rgb(_e2917);
                                        w_enc = _e2918;
                                        let _e2920 = has_authored_flow_uv;
                                        let _e2922 = v_colour_1;
                                        let _e2927 = v_colour_1;
                                        let _e2932 = v_colour_1;
                                        let _e2937 = v_colour_1;
                                        is_fallback_water = ((((!(_e2920) && (_e2922.x > 0.995f)) && (_e2927.y > 0.995f)) && (_e2932.z > 0.995f)) && (_e2937.w > 0.995f));
                                        let _e2943 = is_fallback_water;
                                        if _e2943 {
                                            local_55 = 0.72f;
                                        } else {
                                            let _e2945 = v_colour_1;
                                            local_55 = clamp(_e2945.y, 0f, 1f);
                                        }
                                        let _e2951 = local_55;
                                        base_opac = _e2951;
                                        let _e2953 = base_opac;
                                        let _e2955 = fresnel;
                                        wa = clamp(mix(_e2953, 1f, _e2955), 0f, 1f);
                                        let _e2961 = blend_2;
                                        let _e2963 = wa;
                                        if ((_e2961 == kAlpha) && (_e2963 < 0.004f)) {
                                            discard;
                                        }
                                        let _e2967 = blend_2;
                                        if (_e2967 == kAlpha) {
                                            let _e2969 = w_enc;
                                            let _e2970 = wa;
                                            let _e2971 = (_e2969 * _e2970);
                                            let _e2972 = wa;
                                            local_56 = vec4<f32>(_e2971.x, _e2971.y, _e2971.z, _e2972);
                                        } else {
                                            let _e2977 = w_enc;
                                            local_56 = vec4<f32>(_e2977.x, _e2977.y, _e2977.z, 1f);
                                        }
                                        let _e2984 = local_56;
                                        out_color = _e2984;
                                        return;
                                    }
                                } else {
                                    {
                                        let _e3002 = v_uv0_1;
                                        let _e3003 = draw;
                                        uv_b_saved = (_e3002 * _e3003.tint.zw);
                                        let _e3019 = flags;
                                        if ((_e3019 & kFlagTextured) != 0u) {
                                            {
                                                let _e3030 = frame;
                                                hex_global = ((((kEnableHexTiling && (kWorldPassMode != 2i)) && !(kEnvProbe)) && !(kMobileFast)) && (_e3030.shadow_bias.z > 0.5f));
                                                let _e3037 = hex_global;
                                                let _e3038 = flags;
                                                let _e3046 = flags;
                                                if ((_e3037 && ((_e3038 & 12u) != 0u)) && ((_e3046 & 1048608u) == 0u)) {
                                                    {
                                                        let _e3056 = n_geom;
                                                        let _e3057 = up_10;
                                                        ny_w = smoothstep(0.72f, 0.84f, abs(dot(_e3056, _e3057)));
                                                        let _e3065 = eye_dist;
                                                        dist_w = (1f - smoothstep(180f, 220f, f32(_e3065)));
                                                        let _e3070 = ny_w;
                                                        let _e3071 = dist_w;
                                                        hex_blend = (_e3070 * _e3071);
                                                    }
                                                }
                                                let _e3073 = hex_blend;
                                                use_hex = (_e3073 > 0.001f);
                                                let _e3076 = v_uv0_1;
                                                let _e3077 = draw;
                                                uv_a = (_e3076 * _e3077.tint.xy);
                                                let _e3082 = hex_global;
                                                if _e3082 {
                                                    {
                                                        let _e3083 = uv0_dx_quad;
                                                        let _e3084 = draw;
                                                        uv_a_dx = (_e3083 * _e3084.tint.xy);
                                                        let _e3089 = uv0_dy_quad;
                                                        let _e3090 = draw;
                                                        uv_a_dy = (_e3089 * _e3090.tint.xy);
                                                        let _e3095 = use_hex;
                                                        if _e3095 {
                                                            {
                                                                loop {
                                                                    {
                                                                        let _e3097 = uv_a;
                                                                        let _e3100 = hex_tile_setup(_e3097, (&_bw));
                                                                        hex_a = _e3100;
                                                                        let _e3101 = hex_a;
                                                                        let _e3103 = hex_a;
                                                                        let _e3105 = uv_a_dx;
                                                                        let _e3106 = hex_rot_v(_e3103.cs1_, _e3105);
                                                                        let _e3107 = hex_a;
                                                                        let _e3109 = uv_a_dy;
                                                                        let _e3110 = hex_rot_v(_e3107.cs1_, _e3109);
                                                                        let _e3111 = textureSampleGrad(albedo_tex, albedo_smp, _e3101.uv1_, _e3106, _e3110);
                                                                        _c1_ = _e3111;
                                                                        let _e3113 = hex_a;
                                                                        let _e3115 = hex_a;
                                                                        let _e3117 = uv_a_dx;
                                                                        let _e3118 = hex_rot_v(_e3115.cs2_, _e3117);
                                                                        let _e3119 = hex_a;
                                                                        let _e3121 = uv_a_dy;
                                                                        let _e3122 = hex_rot_v(_e3119.cs2_, _e3121);
                                                                        let _e3123 = textureSampleGrad(albedo_tex, albedo_smp, _e3113.uv2_, _e3118, _e3122);
                                                                        _c2_ = _e3123;
                                                                        let _e3125 = hex_a;
                                                                        let _e3127 = hex_a;
                                                                        let _e3129 = uv_a_dx;
                                                                        let _e3130 = hex_rot_v(_e3127.cs3_, _e3129);
                                                                        let _e3131 = hex_a;
                                                                        let _e3133 = uv_a_dy;
                                                                        let _e3134 = hex_rot_v(_e3131.cs3_, _e3133);
                                                                        let _e3135 = textureSampleGrad(albedo_tex, albedo_smp, _e3125.uv3_, _e3130, _e3134);
                                                                        _c3_ = _e3135;
                                                                        let _e3137 = _c1_;
                                                                        let _e3138 = _c2_;
                                                                        let _e3139 = _c3_;
                                                                        let _e3140 = _bw;
                                                                        let _e3141 = hex_tile_weights(_e3137, _e3138, _e3139, _e3140);
                                                                        hex_w_a = _e3141;
                                                                        let _e3142 = _c1_;
                                                                        let _e3143 = hex_w_a;
                                                                        let _e3146 = _c2_;
                                                                        let _e3147 = hex_w_a;
                                                                        let _e3151 = _c3_;
                                                                        let _e3152 = hex_w_a;
                                                                        t_1 = (((_e3142 * _e3143.x) + (_e3146 * _e3147.y)) + (_e3151 * _e3152.z));
                                                                    }
                                                                    if true {
                                                                        break;
                                                                    }
                                                                }
                                                                let _e3158 = hex_blend;
                                                                if (_e3158 < 0.999f) {
                                                                    {
                                                                        let _e3161 = uv_a;
                                                                        let _e3162 = uv_a_dx;
                                                                        let _e3163 = uv_a_dy;
                                                                        let _e3164 = textureSampleGrad(albedo_tex, albedo_smp, _e3161, _e3162, _e3163);
                                                                        let _e3165 = t_1;
                                                                        let _e3166 = hex_blend;
                                                                        t_1 = mix(_e3164, _e3165, vec4(_e3166));
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e3169 = uv_a;
                                                                let _e3170 = uv_a_dx;
                                                                let _e3171 = uv_a_dy;
                                                                let _e3172 = textureSampleGrad(albedo_tex, albedo_smp, _e3169, _e3170, _e3171);
                                                                t_1 = _e3172;
                                                            }
                                                        }
                                                    }
                                                } else {
                                                    {
                                                        let _e3175 = have_early_cutout;
                                                        if ((kWorldPassMode == 2i) && _e3175) {
                                                            let _e3177 = early_cutout_t;
                                                            local_57 = _e3177;
                                                        } else {
                                                            let _e3178 = uv_a;
                                                            let _e3179 = textureSample(albedo_tex, albedo_smp, _e3178);
                                                            local_57 = _e3179;
                                                        }
                                                        let _e3181 = local_57;
                                                        t_1 = _e3181;
                                                    }
                                                }
                                                let _e3184 = flags;
                                                if ((kWorldPassMode != 2i) && ((_e3184 & 12u) != 0u)) {
                                                    {
                                                        let _e3192 = v_uv0_1;
                                                        let _e3193 = draw;
                                                        uv_b = (_e3192 * _e3193.tint.zw);
                                                        let _e3198 = uv_b;
                                                        uv_b_saved = _e3198;
                                                        let _e3200 = hex_global;
                                                        if _e3200 {
                                                            {
                                                                let _e3201 = uv0_dx_quad;
                                                                let _e3202 = draw;
                                                                uv_b_dx = (_e3201 * _e3202.tint.zw);
                                                                let _e3207 = uv0_dy_quad;
                                                                let _e3208 = draw;
                                                                uv_b_dy = (_e3207 * _e3208.tint.zw);
                                                                let _e3213 = use_hex;
                                                                if _e3213 {
                                                                    {
                                                                        loop {
                                                                            {
                                                                                let _e3215 = uv_b;
                                                                                let _e3218 = hex_tile_setup(_e3215, (&_bw_1));
                                                                                hex_b = _e3218;
                                                                                let _e3219 = hex_b;
                                                                                let _e3221 = hex_b;
                                                                                let _e3223 = uv_b_dx;
                                                                                let _e3224 = hex_rot_v(_e3221.cs1_, _e3223);
                                                                                let _e3225 = hex_b;
                                                                                let _e3227 = uv_b_dy;
                                                                                let _e3228 = hex_rot_v(_e3225.cs1_, _e3227);
                                                                                let _e3229 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3219.uv1_, _e3224, _e3228);
                                                                                _c1_1 = _e3229;
                                                                                let _e3231 = hex_b;
                                                                                let _e3233 = hex_b;
                                                                                let _e3235 = uv_b_dx;
                                                                                let _e3236 = hex_rot_v(_e3233.cs2_, _e3235);
                                                                                let _e3237 = hex_b;
                                                                                let _e3239 = uv_b_dy;
                                                                                let _e3240 = hex_rot_v(_e3237.cs2_, _e3239);
                                                                                let _e3241 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3231.uv2_, _e3236, _e3240);
                                                                                _c2_1 = _e3241;
                                                                                let _e3243 = hex_b;
                                                                                let _e3245 = hex_b;
                                                                                let _e3247 = uv_b_dx;
                                                                                let _e3248 = hex_rot_v(_e3245.cs3_, _e3247);
                                                                                let _e3249 = hex_b;
                                                                                let _e3251 = uv_b_dy;
                                                                                let _e3252 = hex_rot_v(_e3249.cs3_, _e3251);
                                                                                let _e3253 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3243.uv3_, _e3248, _e3252);
                                                                                _c3_1 = _e3253;
                                                                                let _e3255 = _c1_1;
                                                                                let _e3256 = _c2_1;
                                                                                let _e3257 = _c3_1;
                                                                                let _e3258 = _bw_1;
                                                                                let _e3259 = hex_tile_weights(_e3255, _e3256, _e3257, _e3258);
                                                                                hex_w_b = _e3259;
                                                                                let _e3260 = _c1_1;
                                                                                let _e3261 = hex_w_b;
                                                                                let _e3264 = _c2_1;
                                                                                let _e3265 = hex_w_b;
                                                                                let _e3269 = _c3_1;
                                                                                let _e3270 = hex_w_b;
                                                                                b_2 = (((_e3260 * _e3261.x) + (_e3264 * _e3265.y)) + (_e3269 * _e3270.z));
                                                                            }
                                                                            if true {
                                                                                break;
                                                                            }
                                                                        }
                                                                        let _e3276 = hex_blend;
                                                                        if (_e3276 < 0.999f) {
                                                                            {
                                                                                let _e3279 = uv_b;
                                                                                let _e3280 = uv_b_dx;
                                                                                let _e3281 = uv_b_dy;
                                                                                let _e3282 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3279, _e3280, _e3281);
                                                                                let _e3283 = b_2;
                                                                                let _e3284 = hex_blend;
                                                                                b_2 = mix(_e3282, _e3283, vec4(_e3284));
                                                                            }
                                                                        }
                                                                    }
                                                                } else {
                                                                    {
                                                                        let _e3287 = uv_b;
                                                                        let _e3288 = uv_b_dx;
                                                                        let _e3289 = uv_b_dy;
                                                                        let _e3290 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3287, _e3288, _e3289);
                                                                        b_2 = _e3290;
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e3291 = uv_b;
                                                                let _e3292 = textureSample(layer_b_tex, layer_b_smp, _e3291);
                                                                b_2 = _e3292;
                                                            }
                                                        }
                                                        let _e3293 = flags;
                                                        if ((_e3293 & kFlagSplat) != 0u) {
                                                            {
                                                                let _e3297 = v_uv1_1;
                                                                let _e3298 = textureSample(splat_map_tex, splat_map_smp, _e3297);
                                                                sp = _e3298;
                                                                let _e3300 = sp;
                                                                layer_b_w = clamp(_e3300.x, 0f, 1f);
                                                                let _e3305 = t_1;
                                                                let _e3306 = b_2;
                                                                let _e3307 = layer_b_w;
                                                                t_1 = mix(_e3305, _e3306, vec4(_e3307));
                                                                let _e3310 = flags;
                                                                if ((_e3310 & kFlagLayerC) != 0u) {
                                                                    {
                                                                        let _e3314 = draw;
                                                                        tc = unpack2x16float(bitcast<u32>(_e3314.params.w));
                                                                        let _e3320 = tc;
                                                                        if (abs(_e3320.x) < 0.0001f) {
                                                                            let _e3326 = draw;
                                                                            tc.x = _e3326.tint.z;
                                                                        }
                                                                        let _e3329 = tc;
                                                                        if (abs(_e3329.y) < 0.0001f) {
                                                                            let _e3335 = draw;
                                                                            tc.y = _e3335.tint.w;
                                                                        }
                                                                        let _e3338 = v_uv0_1;
                                                                        let _e3339 = tc;
                                                                        uv_c = (_e3338 * _e3339);
                                                                        let _e3343 = hex_global;
                                                                        if _e3343 {
                                                                            {
                                                                                let _e3344 = uv0_dx_quad;
                                                                                let _e3345 = tc;
                                                                                uv_c_dx = (_e3344 * _e3345);
                                                                                let _e3348 = uv0_dy_quad;
                                                                                let _e3349 = tc;
                                                                                uv_c_dy = (_e3348 * _e3349);
                                                                                let _e3352 = use_hex;
                                                                                if _e3352 {
                                                                                    {
                                                                                        loop {
                                                                                            {
                                                                                                loop {
                                                                                                    {
                                                                                                        let _e3356 = uv_c;
                                                                                                        let _e3359 = hex_tile_setup(_e3356, (&_bw_2));
                                                                                                        _hs = _e3359;
                                                                                                        let _e3360 = _hs;
                                                                                                        let _e3362 = _hs;
                                                                                                        let _e3364 = uv_c_dx;
                                                                                                        let _e3365 = hex_rot_v(_e3362.cs1_, _e3364);
                                                                                                        let _e3366 = _hs;
                                                                                                        let _e3368 = uv_c_dy;
                                                                                                        let _e3369 = hex_rot_v(_e3366.cs1_, _e3368);
                                                                                                        let _e3370 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3360.uv1_, _e3365, _e3369);
                                                                                                        _c1_2 = _e3370;
                                                                                                        let _e3372 = _hs;
                                                                                                        let _e3374 = _hs;
                                                                                                        let _e3376 = uv_c_dx;
                                                                                                        let _e3377 = hex_rot_v(_e3374.cs2_, _e3376);
                                                                                                        let _e3378 = _hs;
                                                                                                        let _e3380 = uv_c_dy;
                                                                                                        let _e3381 = hex_rot_v(_e3378.cs2_, _e3380);
                                                                                                        let _e3382 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3372.uv2_, _e3377, _e3381);
                                                                                                        _c2_2 = _e3382;
                                                                                                        let _e3384 = _hs;
                                                                                                        let _e3386 = _hs;
                                                                                                        let _e3388 = uv_c_dx;
                                                                                                        let _e3389 = hex_rot_v(_e3386.cs3_, _e3388);
                                                                                                        let _e3390 = _hs;
                                                                                                        let _e3392 = uv_c_dy;
                                                                                                        let _e3393 = hex_rot_v(_e3390.cs3_, _e3392);
                                                                                                        let _e3394 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3384.uv3_, _e3389, _e3393);
                                                                                                        _c3_2 = _e3394;
                                                                                                        let _e3396 = _c1_2;
                                                                                                        let _e3397 = _c2_2;
                                                                                                        let _e3398 = _c3_2;
                                                                                                        let _e3399 = _bw_2;
                                                                                                        let _e3400 = hex_tile_weights(_e3396, _e3397, _e3398, _e3399);
                                                                                                        _hw = _e3400;
                                                                                                        let _e3401 = _c1_2;
                                                                                                        let _e3402 = _hw;
                                                                                                        let _e3405 = _c2_2;
                                                                                                        let _e3406 = _hw;
                                                                                                        let _e3410 = _c3_2;
                                                                                                        let _e3411 = _hw;
                                                                                                        c_14 = (((_e3401 * _e3402.x) + (_e3405 * _e3406.y)) + (_e3410 * _e3411.z));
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
                                                                                        let _e3419 = hex_blend;
                                                                                        if (_e3419 < 0.999f) {
                                                                                            {
                                                                                                let _e3422 = uv_c;
                                                                                                let _e3423 = uv_c_dx;
                                                                                                let _e3424 = uv_c_dy;
                                                                                                let _e3425 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3422, _e3423, _e3424);
                                                                                                let _e3426 = c_14;
                                                                                                let _e3427 = hex_blend;
                                                                                                c_14 = mix(_e3425, _e3426, vec4(_e3427));
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                } else {
                                                                                    {
                                                                                        let _e3430 = uv_c;
                                                                                        let _e3431 = uv_c_dx;
                                                                                        let _e3432 = uv_c_dy;
                                                                                        let _e3433 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3430, _e3431, _e3432);
                                                                                        c_14 = _e3433;
                                                                                    }
                                                                                }
                                                                            }
                                                                        } else {
                                                                            {
                                                                                let _e3434 = uv_c;
                                                                                let _e3435 = textureSample(layer_c_tex, layer_c_smp, _e3434);
                                                                                c_14 = _e3435;
                                                                            }
                                                                        }
                                                                        let _e3436 = sp;
                                                                        let _e3438 = c_14;
                                                                        wc = clamp((_e3436.y * _e3438.w), 0f, 1f);
                                                                        let _e3445 = wc;
                                                                        layer_c_w = _e3445;
                                                                        let _e3446 = t_1;
                                                                        let _e3447 = c_14;
                                                                        let _e3448 = wc;
                                                                        t_1 = mix(_e3446, _e3447, vec4(_e3448));
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e3455 = eye_dist;
                                                                let _e3460 = flags;
                                                                let _e3465 = flags;
                                                                if (((!(kEnvProbe) && (!(kMobileFast) || (_e3455 < 50f))) && ((_e3460 & kFlagRoad) != 0u)) && ((_e3465 & kFlagRoadNoise) != 0u)) {
                                                                    {
                                                                        let _e3470 = v_uv0_1;
                                                                        let _e3473 = textureSample(splat_map_tex, splat_map_smp, (_e3470 * 0.5f));
                                                                        road_noise_luma = dot(_e3473.xyz, vec3<f32>(0.299f, 0.587f, 0.114f));
                                                                        let _e3480 = road_noise_luma;
                                                                        noise_edge = ((_e3480 - 0.5f) * 0.3f);
                                                                    }
                                                                }
                                                                let _e3485 = v_colour_1;
                                                                raw_b = clamp(_e3485.x, 0f, 1f);
                                                                let _e3493 = raw_b;
                                                                let _e3498 = raw_b;
                                                                edge_mask_b = (smoothstep(0f, 0.12f, _e3493) * (1f - smoothstep(0.88f, 1f, _e3498)));
                                                                let _e3503 = raw_b;
                                                                let _e3504 = noise_edge;
                                                                let _e3505 = edge_mask_b;
                                                                layer_b_w = clamp((_e3503 + (_e3504 * _e3505)), 0f, 1f);
                                                                let _e3511 = t_1;
                                                                let _e3512 = b_2;
                                                                let _e3513 = layer_b_w;
                                                                t_1 = mix(_e3511, _e3512, vec4(_e3513));
                                                                let _e3516 = flags;
                                                                if ((_e3516 & kFlagLayerC) != 0u) {
                                                                    {
                                                                        let _e3520 = draw;
                                                                        tc_1 = unpack2x16float(bitcast<u32>(_e3520.params.w));
                                                                        let _e3526 = tc_1;
                                                                        if (abs(_e3526.x) < 0.0001f) {
                                                                            let _e3532 = draw;
                                                                            tc_1.x = _e3532.tint.z;
                                                                        }
                                                                        let _e3535 = tc_1;
                                                                        if (abs(_e3535.y) < 0.0001f) {
                                                                            let _e3541 = draw;
                                                                            tc_1.y = _e3541.tint.w;
                                                                        }
                                                                        let _e3544 = v_uv0_1;
                                                                        let _e3545 = tc_1;
                                                                        uv_c_1 = (_e3544 * _e3545);
                                                                        let _e3549 = hex_global;
                                                                        if _e3549 {
                                                                            {
                                                                                let _e3550 = uv0_dx_quad;
                                                                                let _e3551 = tc_1;
                                                                                uv_c_dx_1 = (_e3550 * _e3551);
                                                                                let _e3554 = uv0_dy_quad;
                                                                                let _e3555 = tc_1;
                                                                                uv_c_dy_1 = (_e3554 * _e3555);
                                                                                let _e3558 = use_hex;
                                                                                if _e3558 {
                                                                                    {
                                                                                        loop {
                                                                                            {
                                                                                                loop {
                                                                                                    {
                                                                                                        let _e3562 = uv_c_1;
                                                                                                        let _e3565 = hex_tile_setup(_e3562, (&_bw_3));
                                                                                                        _hs_1 = _e3565;
                                                                                                        let _e3566 = _hs_1;
                                                                                                        let _e3568 = _hs_1;
                                                                                                        let _e3570 = uv_c_dx_1;
                                                                                                        let _e3571 = hex_rot_v(_e3568.cs1_, _e3570);
                                                                                                        let _e3572 = _hs_1;
                                                                                                        let _e3574 = uv_c_dy_1;
                                                                                                        let _e3575 = hex_rot_v(_e3572.cs1_, _e3574);
                                                                                                        let _e3576 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3566.uv1_, _e3571, _e3575);
                                                                                                        _c1_3 = _e3576;
                                                                                                        let _e3578 = _hs_1;
                                                                                                        let _e3580 = _hs_1;
                                                                                                        let _e3582 = uv_c_dx_1;
                                                                                                        let _e3583 = hex_rot_v(_e3580.cs2_, _e3582);
                                                                                                        let _e3584 = _hs_1;
                                                                                                        let _e3586 = uv_c_dy_1;
                                                                                                        let _e3587 = hex_rot_v(_e3584.cs2_, _e3586);
                                                                                                        let _e3588 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3578.uv2_, _e3583, _e3587);
                                                                                                        _c2_3 = _e3588;
                                                                                                        let _e3590 = _hs_1;
                                                                                                        let _e3592 = _hs_1;
                                                                                                        let _e3594 = uv_c_dx_1;
                                                                                                        let _e3595 = hex_rot_v(_e3592.cs3_, _e3594);
                                                                                                        let _e3596 = _hs_1;
                                                                                                        let _e3598 = uv_c_dy_1;
                                                                                                        let _e3599 = hex_rot_v(_e3596.cs3_, _e3598);
                                                                                                        let _e3600 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3590.uv3_, _e3595, _e3599);
                                                                                                        _c3_3 = _e3600;
                                                                                                        let _e3602 = _c1_3;
                                                                                                        let _e3603 = _c2_3;
                                                                                                        let _e3604 = _c3_3;
                                                                                                        let _e3605 = _bw_3;
                                                                                                        let _e3606 = hex_tile_weights(_e3602, _e3603, _e3604, _e3605);
                                                                                                        _hw_1 = _e3606;
                                                                                                        let _e3607 = _c1_3;
                                                                                                        let _e3608 = _hw_1;
                                                                                                        let _e3611 = _c2_3;
                                                                                                        let _e3612 = _hw_1;
                                                                                                        let _e3616 = _c3_3;
                                                                                                        let _e3617 = _hw_1;
                                                                                                        c_15 = (((_e3607 * _e3608.x) + (_e3611 * _e3612.y)) + (_e3616 * _e3617.z));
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
                                                                                        let _e3625 = hex_blend;
                                                                                        if (_e3625 < 0.999f) {
                                                                                            {
                                                                                                let _e3628 = uv_c_1;
                                                                                                let _e3629 = uv_c_dx_1;
                                                                                                let _e3630 = uv_c_dy_1;
                                                                                                let _e3631 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3628, _e3629, _e3630);
                                                                                                let _e3632 = c_15;
                                                                                                let _e3633 = hex_blend;
                                                                                                c_15 = mix(_e3631, _e3632, vec4(_e3633));
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                } else {
                                                                                    {
                                                                                        let _e3636 = uv_c_1;
                                                                                        let _e3637 = uv_c_dx_1;
                                                                                        let _e3638 = uv_c_dy_1;
                                                                                        let _e3639 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3636, _e3637, _e3638);
                                                                                        c_15 = _e3639;
                                                                                    }
                                                                                }
                                                                            }
                                                                        } else {
                                                                            {
                                                                                let _e3640 = uv_c_1;
                                                                                let _e3641 = textureSample(layer_c_tex, layer_c_smp, _e3640);
                                                                                c_15 = _e3641;
                                                                            }
                                                                        }
                                                                        let _e3642 = v_colour_1;
                                                                        raw_c = clamp(_e3642.y, 0f, 1f);
                                                                        let _e3650 = raw_c;
                                                                        let _e3655 = raw_c;
                                                                        edge_mask_c = (smoothstep(0f, 0.12f, _e3650) * (1f - smoothstep(0.88f, 1f, _e3655)));
                                                                        let _e3660 = raw_c;
                                                                        let _e3661 = noise_edge;
                                                                        let _e3662 = edge_mask_c;
                                                                        layer_c_w = clamp((_e3660 + (_e3661 * _e3662)), 0f, 1f);
                                                                        let _e3668 = t_1;
                                                                        let _e3669 = c_15;
                                                                        let _e3670 = layer_c_w;
                                                                        t_1 = mix(_e3668, _e3669, vec4(_e3670));
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e3677 = flags;
                                                if (((kWorldPassMode != 2i) && !(kEnvProbe)) && ((_e3677 & kFlagRoad) != 0u)) {
                                                    {
                                                        let _e3682 = flags;
                                                        let _e3687 = eye_dist;
                                                        if (((_e3682 & kFlagRoadNoise) != 0u) && (!(kMobileFast) || (_e3687 < 50f))) {
                                                            {
                                                                let _e3692 = road_noise_luma;
                                                                if (_e3692 >= 0f) {
                                                                    let _e3695 = road_noise_luma;
                                                                    local_58 = _e3695;
                                                                } else {
                                                                    let _e3696 = v_uv0_1;
                                                                    let _e3699 = textureSample(splat_map_tex, splat_map_smp, (_e3696 * 0.5f));
                                                                    local_58 = dot(_e3699.xyz, vec3<f32>(0.299f, 0.587f, 0.114f));
                                                                }
                                                                let _e3707 = local_58;
                                                                rn_spec = _e3707;
                                                                let _e3709 = road_spec_mod;
                                                                let _e3712 = rn_spec;
                                                                road_spec_mod = (_e3709 * mix(0.88f, 1.12f, _e3712));
                                                            }
                                                        }
                                                        let _e3715 = flags;
                                                        let _e3720 = eye_dist;
                                                        if (((_e3715 & kFlagRoadModulate) != 0u) && (!(kMobileFast) || (_e3720 < 85f))) {
                                                            {
                                                                let _e3725 = v_uv1_1;
                                                                let _e3726 = textureSample(spec_map_tex, spec_map_smp, _e3725);
                                                                r_mod = _e3726.xyz;
                                                                let _e3729 = t_1;
                                                                let _e3731 = t_1;
                                                                let _e3737 = r_mod;
                                                                let _e3744 = (_e3731.xyz * clamp(mix(vec3(0.82f), vec3(1.16f), _e3737), vec3(0.75f), vec3(1.22f)));
                                                                t_1.x = _e3744.x;
                                                                t_1.y = _e3744.y;
                                                                t_1.z = _e3744.z;
                                                                let _e3751 = road_spec_mod;
                                                                let _e3754 = r_mod;
                                                                road_spec_mod = (_e3751 * mix(0.86f, 1.14f, dot(_e3754, vec3(0.3333f))));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e3760 = flags;
                                                if ((_e3760 & kFlagVertexLit) != 0u) {
                                                    {
                                                        let _e3764 = v_colour_1;
                                                        vc = max(_e3764.xyz, vec3(0f));
                                                        let _e3770 = t_1;
                                                        let _e3772 = t_1;
                                                        if kMobileFast {
                                                            let _e3774 = vc;
                                                            let _e3775 = vc;
                                                            local_59 = (_e3774 * _e3775);
                                                        } else {
                                                            let _e3777 = vc;
                                                            local_59 = pow(_e3777, vec3(2.2f));
                                                        }
                                                        let _e3782 = local_59;
                                                        let _e3783 = (_e3772.xyz * _e3782);
                                                        t_1.x = _e3783.x;
                                                        t_1.y = _e3783.y;
                                                        t_1.z = _e3783.z;
                                                    }
                                                }
                                            }
                                        } else {
                                            let _e3790 = flags;
                                            if ((_e3790 & kFlagVertexLit) != 0u) {
                                                {
                                                    let _e3794 = v_colour_1;
                                                    vc_1 = max(_e3794.xyz, vec3(0f));
                                                    if kMobileFast {
                                                        let _e3800 = vc_1;
                                                        let _e3801 = vc_1;
                                                        local_60 = (_e3800 * _e3801);
                                                    } else {
                                                        let _e3803 = vc_1;
                                                        local_60 = pow(_e3803, vec3(2.2f));
                                                    }
                                                    let _e3808 = local_60;
                                                    let _e3809 = draw;
                                                    let _e3812 = (_e3808 * _e3809.tint.xyz);
                                                    let _e3813 = v_colour_1;
                                                    t_1 = vec4<f32>(_e3812.x, _e3812.y, _e3812.z, _e3813.w);
                                                }
                                            } else {
                                                {
                                                    let _e3819 = draw;
                                                    let _e3821 = _e3819.tint.xyz;
                                                    t_1 = vec4<f32>(_e3821.x, _e3821.y, _e3821.z, 1f);
                                                }
                                            }
                                        }
                                        let _e3832 = blend_2;
                                        if (((kWorldPassMode == 3i) || (kWorldPassMode == 5i)) && (_e3832 == kAdditive)) {
                                            {
                                                let _e3835 = t_1;
                                                add_col = _e3835;
                                                let _e3837 = flags;
                                                let _e3841 = flags;
                                                let _e3846 = flags;
                                                if ((((_e3837 & kFlagTextured) != 0u) && ((_e3841 & kFlagVertexBlend) != 0u)) && ((_e3846 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e3851 = frame;
                                                        t_sec_1 = _e3851.env_basis_x.w;
                                                        let _e3855 = v_uv0_1;
                                                        let _e3856 = draw;
                                                        base_uv = (_e3855 * _e3856.tint.xy);
                                                        let _e3861 = base_uv;
                                                        let _e3863 = t_sec_1;
                                                        let _e3869 = textureSample(albedo_tex, albedo_smp, (_e3861 + vec2<f32>(0f, (-(_e3863) * 0.78f))));
                                                        f1_ = _e3869;
                                                        let _e3871 = base_uv;
                                                        let _e3877 = t_sec_1;
                                                        let _e3883 = textureSample(albedo_tex, albedo_smp, ((_e3871 * vec2<f32>(1.12f, 0.92f)) + vec2<f32>(0.17f, (-(_e3877) * 1.24f))));
                                                        f2_ = _e3883;
                                                        let _e3885 = f1_;
                                                        let _e3887 = f2_;
                                                        let _e3891 = mix(_e3885.xyz, _e3887.xyz, vec3(0.42f));
                                                        let _e3892 = f1_;
                                                        let _e3894 = f2_;
                                                        add_col = vec4<f32>(_e3891.x, _e3891.y, _e3891.z, clamp(max(_e3892.w, (_e3894.w * 0.85f)), 0f, 1f));
                                                        let _e3906 = v_uv0_1;
                                                        let _e3907 = draw;
                                                        let _e3912 = t_sec_1;
                                                        let _e3918 = textureSample(layer_b_tex, layer_b_smp, ((_e3906 * _e3907.tint.zw) + vec2<f32>(0f, (-(_e3912) * 0.45f))));
                                                        op = _e3918;
                                                        let _e3921 = add_col;
                                                        let _e3923 = op;
                                                        if (_e3923.w < 0.99f) {
                                                            let _e3927 = op;
                                                            local_61 = _e3927.w;
                                                        } else {
                                                            let _e3929 = op;
                                                            local_61 = dot(_e3929.xyz, vec3(0.3333f));
                                                        }
                                                        let _e3935 = local_61;
                                                        add_col.w = (_e3921.w * clamp(_e3935, 0f, 1f));
                                                        let _e3943 = up_10;
                                                        let _e3944 = sun_8;
                                                        sun_above_a = smoothstep(-0.04f, 0.16f, dot(_e3943, _e3944));
                                                        let _e3948 = sky_col;
                                                        let _e3951 = sun_col;
                                                        let _e3953 = sun_above_a;
                                                        foam_lit = ((_e3948 * 0.78f) + (_e3951 * (0.48f * _e3953)));
                                                        let _e3958 = add_col;
                                                        let _e3960 = add_col;
                                                        let _e3962 = foam_lit;
                                                        let _e3968 = (_e3960.xyz * clamp(_e3962, vec3(0.04f), vec3(1.15f)));
                                                        add_col.x = _e3968.x;
                                                        add_col.y = _e3968.y;
                                                        add_col.z = _e3968.z;
                                                    }
                                                }
                                                let _e3975 = add_col;
                                                let _e3977 = add_col;
                                                let _e3980 = v_colour_1;
                                                let _e3983 = draw;
                                                let _e3987 = v_position_1;
                                                let _e3988 = up_10;
                                                let _e3989 = haze_transmittance(_e3987, _e3988);
                                                add_lin = ((((_e3975.xyz * _e3977.w) * _e3980.w) * _e3983.up.w) * _e3989);
                                                let _e3992 = add_lin;
                                                let _e3993 = out_rgb(_e3992);
                                                out_color = vec4<f32>(_e3993.x, _e3993.y, _e3993.z, 0f);
                                                return;
                                            }
                                        } else {
                                            {
                                                let _e4004 = blend_2;
                                                if (((kWorldPassMode == 2i) || (kWorldPassMode == 3i)) && (_e4004 == kCoverage)) {
                                                    {
                                                        let _e4009 = have_early_cutout;
                                                        if ((kWorldPassMode == 2i) && _e4009) {
                                                            {
                                                                let _e4011 = early_a2c_alpha;
                                                                a2c_alpha = _e4011;
                                                            }
                                                        } else {
                                                            {
                                                                let _e4012 = t_1;
                                                                let _e4014 = fwidth(_e4012.w);
                                                                a_fw = clamp(max(_e4014, 0.0001f), 0.015f, 0.16f);
                                                                let _e4021 = t_1;
                                                                if (_e4021.w >= 0.85f) {
                                                                    local_62 = 1f;
                                                                } else {
                                                                    let _e4026 = t_1;
                                                                    let _e4030 = a_fw;
                                                                    local_62 = clamp((((_e4026.w - 0.42f) / _e4030) + 0.5f), 0f, 1f);
                                                                }
                                                                let _e4038 = local_62;
                                                                a2c_alpha = _e4038;
                                                                let _e4039 = flags;
                                                                let _e4043 = t_1;
                                                                let _e4048 = a2c_alpha;
                                                                if ((((_e4039 & kFlagAlphaTest) != 0u) && (_e4043.w < 0.42f)) || (_e4048 <= 0.004f)) {
                                                                    discard;
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e4052 = flags;
                                                if ((_e4052 & kFlagBillboard) != 0u) {
                                                    let _e4056 = t_1;
                                                    let _e4058 = t_1;
                                                    let _e4061 = v_colour_1;
                                                    let _e4070 = (_e4058.xyz * (1.85f * pow(max(_e4061.xyz, vec3(0f)), vec3(1.35f))));
                                                    t_1.x = _e4070.x;
                                                    t_1.y = _e4070.y;
                                                    t_1.z = _e4070.z;
                                                }
                                                let _e4077 = n_geom;
                                                n_16 = _e4077;
                                                let _e4084 = flags;
                                                let _e4089 = flags;
                                                let _e4094 = flags;
                                                let _e4102 = flags;
                                                if (((((!(kEnvProbe) && !(kMobileFast)) && ((_e4084 & kFlagNormalMap) != 0u)) && ((_e4089 & kFlagBillboard) == 0u)) && ((_e4094 & 12u) != 0u)) && ((_e4102 & kFlagRoadModulate) == 0u)) {
                                                    {
                                                        let _e4107 = flags;
                                                        let _e4114 = flags;
                                                        explicit_norm_b = (((_e4107 & 1081344u) == 0u) && ((_e4114 & kFlagWaterNormalB) != 0u));
                                                        let _e4120 = explicit_norm_b;
                                                        if _e4120 {
                                                            {
                                                                spec_slot_is_norm_b = true;
                                                            }
                                                        } else {
                                                            let _e4122 = flags;
                                                            if ((_e4122 & kFlagSpecMap) != 0u) {
                                                                {
                                                                    let _e4129 = textureSampleLevel(spec_map_tex, spec_map_smp, vec2(0.5f), 10f);
                                                                    sp_avg = _e4129;
                                                                    let _e4131 = sp_avg;
                                                                    let _e4135 = sp_avg;
                                                                    let _e4140 = sp_avg;
                                                                    let _e4148 = sp_avg;
                                                                    if ((((_e4131.z < 0.001f) && (_e4135.w > 0.995f)) && (abs((_e4140.x - 0.5f)) < 0.2f)) && (abs((_e4148.y - 0.5f)) < 0.2f)) {
                                                                        {
                                                                            spec_slot_is_norm_b = true;
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e4158 = flags;
                                                let _e4163 = flags;
                                                let _e4168 = draw;
                                                if (((!(kEnvProbe) && ((_e4158 & kFlagNormalMap) != 0u)) && ((_e4163 & kFlagBillboard) == 0u)) && (_e4168.params.z < 0.5f)) {
                                                    {
                                                        if kMobileFast {
                                                            let _e4174 = flags;
                                                            if ((_e4174 & kFlagRoad) != 0u) {
                                                                local_63 = 24f;
                                                            } else {
                                                                local_63 = 22f;
                                                            }
                                                            let _e4181 = local_63;
                                                            local_65 = _e4181;
                                                        } else {
                                                            let _e4182 = flags;
                                                            if ((_e4182 & kFlagRoad) != 0u) {
                                                                local_64 = 95f;
                                                            } else {
                                                                local_64 = 75f;
                                                            }
                                                            let _e4189 = local_64;
                                                            local_65 = _e4189;
                                                        }
                                                        let _e4191 = local_65;
                                                        nm_near = _e4191;
                                                        if kMobileFast {
                                                            let _e4193 = flags;
                                                            if ((_e4193 & kFlagRoad) != 0u) {
                                                                local_66 = 44f;
                                                            } else {
                                                                local_66 = 40f;
                                                            }
                                                            let _e4200 = local_66;
                                                            local_68 = _e4200;
                                                        } else {
                                                            let _e4201 = flags;
                                                            if ((_e4201 & kFlagRoad) != 0u) {
                                                                local_67 = 165f;
                                                            } else {
                                                                local_67 = 130f;
                                                            }
                                                            let _e4208 = local_67;
                                                            local_68 = _e4208;
                                                        }
                                                        let _e4210 = local_68;
                                                        nm_far = _e4210;
                                                        let _e4213 = nm_near;
                                                        let _e4214 = nm_far;
                                                        let _e4215 = eye_dist;
                                                        fade_nm = (1f - smoothstep(_e4213, _e4214, _e4215));
                                                        let _e4219 = fade_nm;
                                                        if (_e4219 > 0.001f) {
                                                            {
                                                                let _e4227 = frame;
                                                                hex_global_nm = (((kEnableHexTiling && (kWorldPassMode != 2i)) && !(kMobileFast)) && (_e4227.shadow_bias.z > 0.5f));
                                                                let _e4234 = v_uv0_1;
                                                                let _e4235 = draw;
                                                                nm_uv = (_e4234 * _e4235.tint.xy);
                                                                let _e4240 = dp1_quad;
                                                                nm_dp1_ = _e4240;
                                                                let _e4242 = dp2_quad;
                                                                nm_dp2_ = _e4242;
                                                                let _e4244 = uv0_dx_quad;
                                                                let _e4245 = draw;
                                                                nm_dx = (_e4244 * _e4245.tint.xy);
                                                                let _e4250 = uv0_dy_quad;
                                                                let _e4251 = draw;
                                                                nm_dy = (_e4250 * _e4251.tint.xy);
                                                                let _e4257 = hex_global_nm;
                                                                if _e4257 {
                                                                    {
                                                                        let _e4258 = use_hex;
                                                                        if _e4258 {
                                                                            {
                                                                                loop {
                                                                                    {
                                                                                        let _e4259 = hex_a;
                                                                                        let _e4261 = hex_a;
                                                                                        let _e4263 = hex_a;
                                                                                        let _e4265 = nm_dx;
                                                                                        let _e4266 = hex_rot_v(_e4263.cs1_, _e4265);
                                                                                        let _e4267 = hex_a;
                                                                                        let _e4269 = nm_dy;
                                                                                        let _e4270 = hex_rot_v(_e4267.cs1_, _e4269);
                                                                                        let _e4271 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4261.uv1_, _e4266, _e4270);
                                                                                        let _e4278 = hex_rot_t(_e4259.cs1_, ((_e4271.xy * 2f) - vec2(1f)));
                                                                                        _n1_ = _e4278;
                                                                                        let _e4280 = hex_a;
                                                                                        let _e4282 = hex_a;
                                                                                        let _e4284 = hex_a;
                                                                                        let _e4286 = nm_dx;
                                                                                        let _e4287 = hex_rot_v(_e4284.cs2_, _e4286);
                                                                                        let _e4288 = hex_a;
                                                                                        let _e4290 = nm_dy;
                                                                                        let _e4291 = hex_rot_v(_e4288.cs2_, _e4290);
                                                                                        let _e4292 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4282.uv2_, _e4287, _e4291);
                                                                                        let _e4299 = hex_rot_t(_e4280.cs2_, ((_e4292.xy * 2f) - vec2(1f)));
                                                                                        _n2_ = _e4299;
                                                                                        let _e4301 = hex_a;
                                                                                        let _e4303 = hex_a;
                                                                                        let _e4305 = hex_a;
                                                                                        let _e4307 = nm_dx;
                                                                                        let _e4308 = hex_rot_v(_e4305.cs3_, _e4307);
                                                                                        let _e4309 = hex_a;
                                                                                        let _e4311 = nm_dy;
                                                                                        let _e4312 = hex_rot_v(_e4309.cs3_, _e4311);
                                                                                        let _e4313 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4303.uv3_, _e4308, _e4312);
                                                                                        let _e4320 = hex_rot_t(_e4301.cs3_, ((_e4313.xy * 2f) - vec2(1f)));
                                                                                        _n3_ = _e4320;
                                                                                        let _e4322 = _n1_;
                                                                                        let _e4323 = hex_w_a;
                                                                                        let _e4326 = _n2_;
                                                                                        let _e4327 = hex_w_a;
                                                                                        let _e4331 = _n3_;
                                                                                        let _e4332 = hex_w_a;
                                                                                        nm_dxy = (((_e4322 * _e4323.x) + (_e4326 * _e4327.y)) + (_e4331 * _e4332.z));
                                                                                    }
                                                                                    if true {
                                                                                        break;
                                                                                    }
                                                                                }
                                                                                let _e4338 = hex_blend;
                                                                                if (_e4338 < 0.999f) {
                                                                                    {
                                                                                        let _e4341 = nm_uv;
                                                                                        let _e4342 = nm_dx;
                                                                                        let _e4343 = nm_dy;
                                                                                        let _e4344 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4341, _e4342, _e4343);
                                                                                        let _e4351 = nm_dxy;
                                                                                        let _e4352 = hex_blend;
                                                                                        nm_dxy = mix(((_e4344.xy * 2f) - vec2(1f)), _e4351, vec2(_e4352));
                                                                                    }
                                                                                }
                                                                            }
                                                                        } else {
                                                                            {
                                                                                let _e4355 = nm_uv;
                                                                                let _e4356 = nm_dx;
                                                                                let _e4357 = nm_dy;
                                                                                let _e4358 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4355, _e4356, _e4357);
                                                                                nm_dxy = ((_e4358.xy * 2f) - vec2(1f));
                                                                            }
                                                                        }
                                                                    }
                                                                } else {
                                                                    {
                                                                        let _e4365 = nm_uv;
                                                                        let _e4366 = nm_dx;
                                                                        let _e4367 = nm_dy;
                                                                        let _e4368 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4365, _e4366, _e4367);
                                                                        nm_dxy = ((_e4368.xy * 2f) - vec2(1f));
                                                                    }
                                                                }
                                                                let _e4375 = n_geom;
                                                                let _e4376 = nm_dp1_;
                                                                let _e4377 = nm_dp2_;
                                                                let _e4378 = nm_dx;
                                                                let _e4379 = nm_dy;
                                                                let _e4380 = nm_dxy;
                                                                let _e4381 = perturb_normal_dxy_dp_duv(_e4375, _e4376, _e4377, _e4378, _e4379, _e4380);
                                                                np = _e4381;
                                                                let _e4385 = spec_slot_is_norm_b;
                                                                let _e4386 = layer_b_w;
                                                                if (_e4385 && (_e4386 > 0.01f)) {
                                                                    {
                                                                        let _e4390 = uv0_dx_quad;
                                                                        let _e4391 = draw;
                                                                        sb_dx = (_e4390 * _e4391.tint.zw);
                                                                        let _e4396 = uv0_dy_quad;
                                                                        let _e4397 = draw;
                                                                        sb_dy = (_e4396 * _e4397.tint.zw);
                                                                        let _e4403 = hex_global_nm;
                                                                        let _e4404 = use_hex;
                                                                        if (_e4403 && _e4404) {
                                                                            {
                                                                                loop {
                                                                                    {
                                                                                        let _e4406 = hex_b;
                                                                                        let _e4408 = hex_b;
                                                                                        let _e4410 = hex_b;
                                                                                        let _e4412 = sb_dx;
                                                                                        let _e4413 = hex_rot_v(_e4410.cs1_, _e4412);
                                                                                        let _e4414 = hex_b;
                                                                                        let _e4416 = sb_dy;
                                                                                        let _e4417 = hex_rot_v(_e4414.cs1_, _e4416);
                                                                                        let _e4418 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4408.uv1_, _e4413, _e4417);
                                                                                        let _e4425 = hex_rot_t(_e4406.cs1_, ((_e4418.xy * 2f) - vec2(1f)));
                                                                                        _n1_1 = _e4425;
                                                                                        let _e4427 = hex_b;
                                                                                        let _e4429 = hex_b;
                                                                                        let _e4431 = hex_b;
                                                                                        let _e4433 = sb_dx;
                                                                                        let _e4434 = hex_rot_v(_e4431.cs2_, _e4433);
                                                                                        let _e4435 = hex_b;
                                                                                        let _e4437 = sb_dy;
                                                                                        let _e4438 = hex_rot_v(_e4435.cs2_, _e4437);
                                                                                        let _e4439 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4429.uv2_, _e4434, _e4438);
                                                                                        let _e4446 = hex_rot_t(_e4427.cs2_, ((_e4439.xy * 2f) - vec2(1f)));
                                                                                        _n2_1 = _e4446;
                                                                                        let _e4448 = hex_b;
                                                                                        let _e4450 = hex_b;
                                                                                        let _e4452 = hex_b;
                                                                                        let _e4454 = sb_dx;
                                                                                        let _e4455 = hex_rot_v(_e4452.cs3_, _e4454);
                                                                                        let _e4456 = hex_b;
                                                                                        let _e4458 = sb_dy;
                                                                                        let _e4459 = hex_rot_v(_e4456.cs3_, _e4458);
                                                                                        let _e4460 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4450.uv3_, _e4455, _e4459);
                                                                                        let _e4467 = hex_rot_t(_e4448.cs3_, ((_e4460.xy * 2f) - vec2(1f)));
                                                                                        _n3_1 = _e4467;
                                                                                        let _e4469 = _n1_1;
                                                                                        let _e4470 = hex_w_b;
                                                                                        let _e4473 = _n2_1;
                                                                                        let _e4474 = hex_w_b;
                                                                                        let _e4478 = _n3_1;
                                                                                        let _e4479 = hex_w_b;
                                                                                        nm_b_dxy = (((_e4469 * _e4470.x) + (_e4473 * _e4474.y)) + (_e4478 * _e4479.z));
                                                                                    }
                                                                                    if true {
                                                                                        break;
                                                                                    }
                                                                                }
                                                                                let _e4485 = hex_blend;
                                                                                if (_e4485 < 0.999f) {
                                                                                    {
                                                                                        let _e4488 = uv_b_saved;
                                                                                        let _e4489 = sb_dx;
                                                                                        let _e4490 = sb_dy;
                                                                                        let _e4491 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4488, _e4489, _e4490);
                                                                                        let _e4498 = nm_b_dxy;
                                                                                        let _e4499 = hex_blend;
                                                                                        nm_b_dxy = mix(((_e4491.xy * 2f) - vec2(1f)), _e4498, vec2(_e4499));
                                                                                    }
                                                                                }
                                                                            }
                                                                        } else {
                                                                            {
                                                                                let _e4502 = uv_b_saved;
                                                                                let _e4503 = sb_dx;
                                                                                let _e4504 = sb_dy;
                                                                                let _e4505 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4502, _e4503, _e4504);
                                                                                nm_b_dxy = ((_e4505.xy * 2f) - vec2(1f));
                                                                            }
                                                                        }
                                                                        let _e4512 = n_geom;
                                                                        let _e4513 = dp1_quad;
                                                                        let _e4514 = dp2_quad;
                                                                        let _e4515 = sb_dx;
                                                                        let _e4516 = sb_dy;
                                                                        let _e4517 = nm_b_dxy;
                                                                        let _e4518 = perturb_normal_dxy_dp_duv(_e4512, _e4513, _e4514, _e4515, _e4516, _e4517);
                                                                        np_b = _e4518;
                                                                        let _e4520 = np;
                                                                        np_h0_ = _e4520;
                                                                        let _e4522 = np_b;
                                                                        np_h1_ = _e4522;
                                                                        let _e4524 = np_h0_;
                                                                        let _e4525 = np_h1_;
                                                                        let _e4526 = layer_b_w;
                                                                        np_m = mix(_e4524, _e4525, vec3(_e4526));
                                                                        let _e4530 = np_m;
                                                                        let _e4531 = np_m;
                                                                        np_l2_ = dot(_e4530, _e4531);
                                                                        let _e4534 = np_l2_;
                                                                        if (_e4534 > 0.000001f) {
                                                                            let _e4537 = np_m;
                                                                            let _e4538 = np_l2_;
                                                                            local_69 = vec3<f32>((_e4537 * inverseSqrt(_e4538)));
                                                                        } else {
                                                                            let _e4542 = n_geom;
                                                                            local_69 = _e4542;
                                                                        }
                                                                        let _e4544 = local_69;
                                                                        np = _e4544;
                                                                    }
                                                                }
                                                                let _e4545 = spec_slot_is_norm_b;
                                                                let _e4547 = flags;
                                                                let _e4552 = layer_b_w;
                                                                let _e4555 = layer_c_w;
                                                                if ((!(_e4545) && ((_e4547 & kFlagRoad) != 0u)) && ((_e4552 > 0.01f) || (_e4555 > 0.01f))) {
                                                                    {
                                                                        let _e4560 = nm_strength;
                                                                        let _e4563 = layer_b_w;
                                                                        let _e4567 = layer_c_w;
                                                                        nm_strength = (_e4560 * (mix(1f, 0.58f, _e4563) * mix(1f, 0.45f, _e4567)));
                                                                    }
                                                                }
                                                                let _e4571 = n_geom;
                                                                n_h0_ = _e4571;
                                                                let _e4573 = np;
                                                                n_h1_ = _e4573;
                                                                let _e4575 = n_h0_;
                                                                let _e4576 = n_h1_;
                                                                let _e4577 = fade_nm;
                                                                let _e4578 = nm_strength;
                                                                n_m = mix(_e4575, _e4576, vec3((_e4577 * _e4578)));
                                                                let _e4583 = n_m;
                                                                let _e4584 = n_m;
                                                                n_l2_ = dot(_e4583, _e4584);
                                                                let _e4587 = n_l2_;
                                                                if (_e4587 > 0.000001f) {
                                                                    let _e4590 = n_m;
                                                                    let _e4591 = n_l2_;
                                                                    local_70 = vec3<f32>((_e4590 * inverseSqrt(_e4591)));
                                                                } else {
                                                                    let _e4595 = n_geom;
                                                                    local_70 = _e4595;
                                                                }
                                                                let _e4597 = local_70;
                                                                n_16 = _e4597;
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e4601 = flags;
                                                let _e4606 = spec_slot_is_norm_b;
                                                let _e4609 = flags;
                                                let _e4614 = flags;
                                                let _e4622 = flags;
                                                has_real_spec = ((((!(kEnvProbe) && ((_e4601 & kFlagSpecMap) != 0u)) && !(_e4606)) && ((_e4609 & kFlagBillboard) == 0u)) && !(((kMobileFast && ((_e4614 & 12u) != 0u)) && ((_e4622 & kFlagNormalMap) != 0u))));
                                                let _e4630 = has_real_spec;
                                                if _e4630 {
                                                    {
                                                        let _e4631 = v_uv0_1;
                                                        let _e4632 = draw;
                                                        sp_uv = (_e4631 * _e4632.tint.xy);
                                                        let _e4637 = uv0_dx_quad;
                                                        let _e4638 = draw;
                                                        sp_dx = (_e4637 * _e4638.tint.xy);
                                                        let _e4643 = uv0_dy_quad;
                                                        let _e4644 = draw;
                                                        sp_dy = (_e4643 * _e4644.tint.xy);
                                                        let _e4652 = frame;
                                                        let _e4658 = use_hex;
                                                        if (((kEnableHexTiling && !(kMobileFast)) && (_e4652.shadow_bias.z > 0.5f)) && _e4658) {
                                                            {
                                                                loop {
                                                                    {
                                                                        let _e4660 = hex_a;
                                                                        let _e4662 = hex_a;
                                                                        let _e4664 = sp_dx;
                                                                        let _e4665 = hex_rot_v(_e4662.cs1_, _e4664);
                                                                        let _e4666 = hex_a;
                                                                        let _e4668 = sp_dy;
                                                                        let _e4669 = hex_rot_v(_e4666.cs1_, _e4668);
                                                                        let _e4670 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4660.uv1_, _e4665, _e4669);
                                                                        _s1_ = _e4670;
                                                                        let _e4672 = hex_a;
                                                                        let _e4674 = hex_a;
                                                                        let _e4676 = sp_dx;
                                                                        let _e4677 = hex_rot_v(_e4674.cs2_, _e4676);
                                                                        let _e4678 = hex_a;
                                                                        let _e4680 = sp_dy;
                                                                        let _e4681 = hex_rot_v(_e4678.cs2_, _e4680);
                                                                        let _e4682 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4672.uv2_, _e4677, _e4681);
                                                                        _s2_ = _e4682;
                                                                        let _e4684 = hex_a;
                                                                        let _e4686 = hex_a;
                                                                        let _e4688 = sp_dx;
                                                                        let _e4689 = hex_rot_v(_e4686.cs3_, _e4688);
                                                                        let _e4690 = hex_a;
                                                                        let _e4692 = sp_dy;
                                                                        let _e4693 = hex_rot_v(_e4690.cs3_, _e4692);
                                                                        let _e4694 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4684.uv3_, _e4689, _e4693);
                                                                        _s3_ = _e4694;
                                                                        let _e4696 = _s1_;
                                                                        let _e4697 = hex_w_a;
                                                                        let _e4700 = _s2_;
                                                                        let _e4701 = hex_w_a;
                                                                        let _e4705 = _s3_;
                                                                        let _e4706 = hex_w_a;
                                                                        sp_sample = (((_e4696 * _e4697.x) + (_e4700 * _e4701.y)) + (_e4705 * _e4706.z));
                                                                    }
                                                                    if true {
                                                                        break;
                                                                    }
                                                                }
                                                                let _e4712 = hex_blend;
                                                                if (_e4712 < 0.999f) {
                                                                    {
                                                                        let _e4715 = sp_uv;
                                                                        let _e4716 = sp_dx;
                                                                        let _e4717 = sp_dy;
                                                                        let _e4718 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4715, _e4716, _e4717);
                                                                        let _e4719 = sp_sample;
                                                                        let _e4720 = hex_blend;
                                                                        sp_sample = mix(_e4718, _e4719, vec4(_e4720));
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e4723 = sp_uv;
                                                                let _e4724 = sp_dx;
                                                                let _e4725 = sp_dy;
                                                                let _e4726 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4723, _e4724, _e4725);
                                                                sp_sample = _e4726;
                                                            }
                                                        }
                                                        let _e4727 = sp_sample;
                                                        spec_mask = dot(_e4727.xyz, vec3(0.3333f));
                                                    }
                                                }
                                                let _e4738 = flags;
                                                if ((_e4738 & 1097776u) == 0u) {
                                                    {
                                                        let _e4751 = draw;
                                                        lmp = unpack2x16float(bitcast<u32>(_e4751.params.w));
                                                        let _e4757 = lmp;
                                                        let _e4762 = lmp;
                                                        if ((_e4757.y < -0.01f) && (_e4762.y >= -4.5f)) {
                                                            {
                                                                let _e4768 = lmp;
                                                                refl_strength = -(_e4768.y);
                                                                let _e4771 = flags;
                                                                let _e4775 = lmp;
                                                                let _e4780 = lmp;
                                                                if ((((_e4771 & kFlagLightMap) != 0u) && (_e4775.x > 0.01f)) && (_e4780.x <= 6f)) {
                                                                    let _e4785 = lmp;
                                                                    lm_scale = _e4785.x;
                                                                }
                                                            }
                                                        } else {
                                                            let _e4787 = flags;
                                                            let _e4791 = lmp;
                                                            let _e4796 = lmp;
                                                            if ((((_e4787 & kFlagLightMap) != 0u) && (_e4791.x > 0.01f)) && (_e4796.x <= 6f)) {
                                                                {
                                                                    let _e4801 = lmp;
                                                                    lm_scale = _e4801.x;
                                                                    let _e4803 = lmp;
                                                                    let _e4807 = lmp;
                                                                    if ((_e4803.y >= 0f) && (_e4807.y <= 0.5f)) {
                                                                        let _e4812 = lmp;
                                                                        ao_floor = _e4812.y;
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e4816 = flags;
                                                let _e4820 = flags;
                                                if (((_e4816 & kFlagAoMap) != 0u) && ((_e4820 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e4825 = ao_floor;
                                                        let _e4827 = ao_floor;
                                                        let _e4829 = v_uv2_1;
                                                        let _e4830 = textureSample(ao_map_tex, ao_map_smp, _e4829);
                                                        ao = (_e4825 + ((1f - _e4827) * _e4830.y));
                                                    }
                                                }
                                                let _e4834 = n_16;
                                                let _e4835 = sun_8;
                                                ndl = max(dot(_e4834, _e4835), 0f);
                                                let _e4842 = flags;
                                                is_bb_shadow = ((_e4842 & kFlagBillboard) != 0u);
                                                let _e4847 = flags;
                                                let _e4851 = flags;
                                                is_flag_cloth = (((_e4847 & kFlagAnimFlag) != 0u) && ((_e4851 & kFlagGrass) == 0u));
                                                let _e4857 = is_bb_shadow;
                                                let _e4858 = flags;
                                                is_fol_soft = (_e4857 || ((_e4858 & kFlagAnimFlag) != 0u));
                                                let _e4864 = shadow_scale;
                                                let _e4867 = is_bb_shadow;
                                                let _e4868 = ndl;
                                                let _e4875 = eye_dist;
                                                if (((_e4864 > 0.001f) && (_e4867 || (_e4868 > 0f))) && ((!(kMobileFast) || kThreeCascades) || (_e4875 < 420f))) {
                                                    {
                                                        let _e4880 = is_flag_cloth;
                                                        if _e4880 {
                                                            let _e4881 = v_position_1;
                                                            let _e4882 = up_10;
                                                            let _e4886 = sun_8;
                                                            local_71 = ((_e4881 + (_e4882 * 0.35f)) + (_e4886 * 0.25f));
                                                        } else {
                                                            let _e4890 = v_position_1;
                                                            local_71 = _e4890;
                                                        }
                                                        let _e4892 = local_71;
                                                        sh_pos = _e4892;
                                                        let _e4894 = sh_pos;
                                                        let _e4895 = is_bb_shadow;
                                                        let _e4896 = is_flag_cloth;
                                                        if (_e4895 || _e4896) {
                                                            let _e4898 = up_10;
                                                            local_72 = _e4898;
                                                        } else {
                                                            let _e4899 = n_geom;
                                                            local_72 = _e4899;
                                                        }
                                                        let _e4901 = local_72;
                                                        let _e4902 = is_bb_shadow;
                                                        let _e4904 = is_flag_cloth;
                                                        let _e4907 = blend_2;
                                                        let _e4912 = blend_2;
                                                        let _e4915 = is_bb_shadow;
                                                        let _e4917 = is_flag_cloth;
                                                        let _e4919 = eye_dist;
                                                        let _e4924 = sun_shadow(_e4894, _e4901, ((!(_e4902) && !(_e4904)) && (_e4907 != kCoverage)), (((((kWorldPassMode == 2i) || (_e4912 == kCoverage)) || _e4915) || _e4917) || (kMobileFast && (_e4919 > 24f))));
                                                        s_val = _e4924;
                                                        let _e4926 = is_flag_cloth;
                                                        if _e4926 {
                                                            let _e4929 = s_val;
                                                            local_74 = mix(0.62f, 1f, _e4929);
                                                        } else {
                                                            let _e4931 = is_fol_soft;
                                                            if _e4931 {
                                                                let _e4934 = s_val;
                                                                local_73 = mix(0.38f, 1f, _e4934);
                                                            } else {
                                                                let _e4936 = s_val;
                                                                local_73 = _e4936;
                                                            }
                                                            let _e4938 = local_73;
                                                            local_74 = _e4938;
                                                        }
                                                        let _e4940 = local_74;
                                                        raw_shade = _e4940;
                                                    }
                                                }
                                                let _e4942 = raw_shade;
                                                let _e4943 = shadow_scale;
                                                shade = mix(1f, _e4942, _e4943);
                                                let _e4946 = frame;
                                                if (_e4946.sun_color.w >= 0f) {
                                                    let _e4951 = frame;
                                                    local_75 = max(_e4951.car_light_top.w, 0.01f);
                                                } else {
                                                    local_75 = 1f;
                                                }
                                                let _e4958 = local_75;
                                                ibl_amb = _e4958;
                                                let _e4960 = flags;
                                                let _e4969 = flags;
                                                is_prop_pix = (((_e4960 & 896u) != 0u) && ((_e4969 & kFlagBillboard) == 0u));
                                                let _e4975 = is_fol_soft;
                                                let _e4976 = flags;
                                                let _e4981 = is_flag_cloth;
                                                is_veg_pix = ((_e4975 || ((_e4976 & kFlagGrass) != 0u)) && !(_e4981));
                                                let _e4985 = frame;
                                                if (_e4985.ground_color.w >= -0.5f) {
                                                    local_76 = 1f;
                                                } else {
                                                    local_76 = 0f;
                                                }
                                                let _e4994 = local_76;
                                                let _e4998 = up_10;
                                                let _e4999 = sun_8;
                                                let _e5004 = frame;
                                                day_bounce = ((_e4994 * smoothstep(-0.02f, 0.18f, dot(_e4998, _e4999))) * (1f - clamp(_e5004.sky_color.w, 0f, 1f)));
                                                let _e5013 = is_veg_pix;
                                                if _e5013 {
                                                    local_78 = 1.38f;
                                                } else {
                                                    let _e5015 = is_prop_pix;
                                                    if _e5015 {
                                                        local_77 = 1.28f;
                                                    } else {
                                                        local_77 = 1.22f;
                                                    }
                                                    let _e5019 = local_77;
                                                    local_78 = _e5019;
                                                }
                                                let _e5021 = local_78;
                                                amb_day_gain = _e5021;
                                                let _e5023 = is_prop_pix;
                                                let _e5024 = is_veg_pix;
                                                if (_e5023 || _e5024) {
                                                    let _e5027 = sky_col;
                                                    let _e5030 = gnd_col;
                                                    local_79 = ((0.72f * _e5027) + (0.28f * _e5030));
                                                } else {
                                                    let _e5033 = gnd_col;
                                                    let _e5034 = sky_col;
                                                    let _e5037 = n_16;
                                                    let _e5038 = up_10;
                                                    local_79 = mix(_e5033, _e5034, vec3((0.5f + (0.5f * dot(_e5037, _e5038)))));
                                                }
                                                let _e5045 = local_79;
                                                let _e5047 = amb_day_gain;
                                                let _e5048 = day_bounce;
                                                hemi_amb = (_e5045 * mix(1f, _e5047, _e5048));
                                                let _e5052 = draw;
                                                let _e5055 = draw;
                                                emissive_force = clamp(((_e5052.params.z - floor((_e5055.params.z + 0.01f))) / 0.45f), 0f, 1f);
                                                let _e5068 = flags;
                                                has_lm = ((_e5068 & kFlagLightMap) != 0u);
                                                let _e5073 = flags;
                                                has_em = ((_e5073 & kFlagEmissiveMap) != 0u);
                                                let _e5081 = has_lm;
                                                if _e5081 {
                                                    {
                                                        let _e5082 = frame;
                                                        let _e5085 = emissive_force;
                                                        lm_gain = max(_e5082.sky_color.w, _e5085);
                                                        let _e5088 = lm_gain;
                                                        if (_e5088 > 0.002f) {
                                                            {
                                                                let _e5091 = v_uv2_1;
                                                                let _e5092 = sample_light_map_clamp(_e5091);
                                                                let _e5094 = lm_gain;
                                                                let _e5095 = lm_scale;
                                                                lm_irrad = (_e5092.xyz * (_e5094 * _e5095));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e5098 = blend_2;
                                                let _e5100 = flags;
                                                let _e5110 = flags;
                                                is_terrain_or_road = (((_e5098 == kOpaque) && ((_e5100 & 1048588u) != 0u)) && ((_e5110 & 229424u) == 0u));
                                                let _e5125 = is_terrain_or_road;
                                                let _e5126 = v_colour_1;
                                                if (_e5125 && (_e5126.w < 0.995f)) {
                                                    let _e5131 = v_colour_1;
                                                    let _e5133 = v_colour_1;
                                                    local_80 = (_e5131.w * _e5133.w);
                                                } else {
                                                    local_80 = 1f;
                                                }
                                                let _e5138 = local_80;
                                                vcol_a_dark = _e5138;
                                                let _e5140 = t_1;
                                                let _e5142 = vcol_a_dark;
                                                albedo_shaded = (_e5140.xyz * _e5142);
                                                let _e5145 = is_prop_pix;
                                                let _e5147 = is_fol_soft;
                                                let _e5150 = shadow_scale;
                                                if ((!(_e5145) && !(_e5147)) && (_e5150 > 0.001f)) {
                                                    let _e5155 = shade;
                                                    let _e5157 = shadow_scale;
                                                    let _e5159 = shadow_ambient_tint(((1f - _e5155) * _e5157));
                                                    local_81 = _e5159;
                                                } else {
                                                    local_81 = vec3(1f);
                                                }
                                                let _e5163 = local_81;
                                                sh_amb_mod = _e5163;
                                                let _e5165 = is_veg_pix;
                                                if _e5165 {
                                                    let _e5166 = ndl;
                                                    let _e5167 = n_16;
                                                    let _e5168 = sun_8;
                                                    local_82 = mix(_e5166, clamp(((dot(_e5167, _e5168) * 0.55f) + 0.45f), 0f, 1f), 0.65f);
                                                } else {
                                                    let _e5179 = ndl;
                                                    local_82 = _e5179;
                                                }
                                                let _e5181 = local_82;
                                                ndl_eff = _e5181;
                                                let _e5183 = sun_col;
                                                let _e5186 = day_bounce;
                                                let _e5189 = ndl_eff;
                                                let _e5191 = shade;
                                                let _e5193 = hemi_amb;
                                                let _e5194 = sh_amb_mod;
                                                let _e5197 = ao;
                                                let _e5199 = lm_irrad;
                                                light = ((((((_e5183 * mix(1f, 1.18f, _e5186)) * _e5189) * _e5191) + (_e5193 * _e5194)) * _e5197) + _e5199);
                                                let _e5202 = albedo_shaded;
                                                let _e5203 = light;
                                                let _e5205 = draw;
                                                colour_4 = ((_e5202 * _e5203) * _e5205.up.w);
                                                let _e5210 = flags;
                                                is_tree_foliage = ((_e5210 & 393216u) == 393216u);
                                                let _e5220 = flags;
                                                let _e5227 = is_tree_foliage;
                                                is_foliage_sss = (((_e5220 & 262176u) != 0u) || _e5227);
                                                let _e5230 = is_foliage_sss;
                                                if _e5230 {
                                                    {
                                                        let _e5231 = up_10;
                                                        let _e5232 = sun_8;
                                                        sun_elev_fol = clamp(dot(_e5231, _e5232), 0f, 1f);
                                                        let _e5240 = sun_elev_fol;
                                                        sss_vis = smoothstep(0.02f, 0.22f, _e5240);
                                                        let _e5243 = sss_vis;
                                                        if (_e5243 > 0.001f) {
                                                            {
                                                                let _e5246 = view;
                                                                let _e5247 = sun_8;
                                                                bs_d = clamp(dot(_e5246, -(_e5247)), 0f, 1f);
                                                                let _e5254 = bs_d;
                                                                back_scatter = pow(_e5254, 1.8f);
                                                                let _e5258 = n_16;
                                                                let _e5260 = sun_8;
                                                                rim_wrap = clamp(((dot(-(_e5258), _e5260) * 0.5f) + 0.5f), 0f, 1f);
                                                                let _e5270 = flags;
                                                                if ((_e5270 & kFlagBillboard) != 0u) {
                                                                    local_83 = 0.92f;
                                                                } else {
                                                                    local_83 = 1.02f;
                                                                }
                                                                let _e5277 = local_83;
                                                                let _e5278 = sss_vis;
                                                                sss_gain = (_e5277 * _e5278);
                                                                let _e5281 = t_1;
                                                                let _e5288 = sun_col;
                                                                let _e5290 = back_scatter;
                                                                let _e5293 = rim_wrap;
                                                                let _e5300 = shade;
                                                                let _e5303 = sss_gain;
                                                                let _e5305 = ao;
                                                                fol_sss = ((((((_e5281.xyz * vec3<f32>(1.28f, 1.1f, 0.76f)) * _e5288) * ((_e5290 * 0.58f) + (_e5293 * 0.42f))) * mix(0.6f, 1f, _e5300)) * _e5303) * _e5305);
                                                                let _e5308 = colour_4;
                                                                let _e5309 = fol_sss;
                                                                let _e5310 = draw;
                                                                colour_4 = (_e5308 + (_e5309 * _e5310.up.w));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e5323 = flags;
                                                let _e5328 = flags;
                                                is_road_pix = (((kWorldPassMode != 2i) && ((_e5323 & kFlagRoad) != 0u)) && ((_e5328 & kFlagBillboard) == 0u));
                                                let _e5334 = is_road_pix;
                                                if _e5334 {
                                                    {
                                                        let _e5336 = t_1;
                                                        inv_b = (1f / max(_e5336.z, 0.02f));
                                                        let _e5342 = t_1;
                                                        let _e5344 = inv_b;
                                                        rb_ratio = (_e5342.x * _e5344);
                                                        let _e5347 = t_1;
                                                        let _e5349 = inv_b;
                                                        gb_ratio = (_e5347.y * _e5349);
                                                        let _e5352 = t_1;
                                                        let _e5354 = t_1;
                                                        rg_ratio = (_e5352.x / max(_e5354.y, 0.02f));
                                                        let _e5362 = rb_ratio;
                                                        let _e5366 = gb_ratio;
                                                        let _e5372 = rg_ratio;
                                                        ochre_mask = ((smoothstep(1.3f, 1.85f, _e5362) * smoothstep(1.1f, 1.42f, _e5366)) * (1f - smoothstep(1.75f, 2.35f, _e5372)));
                                                        let _e5377 = has_real_spec;
                                                        if _e5377 {
                                                            let _e5378 = ochre_mask;
                                                            local_84 = (_e5378 * 0.78f);
                                                        } else {
                                                            let _e5381 = ochre_mask;
                                                            local_84 = _e5381;
                                                        }
                                                        let _e5383 = local_84;
                                                        dirt_road = _e5383;
                                                        let _e5387 = dirt_road;
                                                        road_asphalt_w = (1f - (0.86f * _e5387));
                                                        let _e5393 = layer_b_w;
                                                        let _e5397 = layer_c_w;
                                                        let _e5400 = road_asphalt_w;
                                                        road_layer_spec = ((mix(1f, 0.4f, _e5393) * mix(1f, 0.26f, _e5397)) * _e5400);
                                                        let _e5404 = layer_b_w;
                                                        let _e5408 = layer_c_w;
                                                        let _e5413 = dirt_road;
                                                        road_layer_gloss = ((mix(1f, 0.34f, _e5404) * mix(1f, 0.22f, _e5408)) * mix(1f, 0.25f, _e5413));
                                                        if kEnableSsr {
                                                            let _e5418 = spec_mask;
                                                            let _e5421 = road_spec_mod;
                                                            let _e5423 = road_layer_spec;
                                                            surf_gloss = clamp((((0.18f + (0.24f * _e5418)) * _e5421) * _e5423), 0.02f, 0.44f);
                                                        }
                                                        let _e5431 = up_10;
                                                        let _e5432 = sun_8;
                                                        let _e5436 = frame;
                                                        road_day = (smoothstep(-0.04f, 0.16f, dot(_e5431, _e5432)) * (1f - clamp(_e5436.sky_color.w, 0f, 1f)));
                                                        let _e5445 = road_day;
                                                        if (_e5445 > 0.001f) {
                                                            {
                                                                let _e5448 = n_16;
                                                                let _e5449 = view;
                                                                nv_road = clamp(dot(_e5448, _e5449), 0f, 1f);
                                                                let _e5455 = view;
                                                                let _e5457 = n_16;
                                                                road_refl_dir = reflect(-(_e5455), _e5457);
                                                                let _e5460 = road_refl_dir;
                                                                let _e5461 = sun_8;
                                                                rs_dot = max(dot(_e5460, _e5461), 0f);
                                                                let _e5466 = rs_dot;
                                                                let _e5467 = rs_dot;
                                                                rs2_ = (_e5466 * _e5467);
                                                                if kMobileFast {
                                                                    let _e5470 = rs2_;
                                                                    let _e5471 = rs2_;
                                                                    local_85 = (_e5470 * _e5471);
                                                                } else {
                                                                    let _e5473 = rs_dot;
                                                                    local_85 = pow(_e5473, 4.5f);
                                                                }
                                                                let _e5477 = local_85;
                                                                road_sun_align = _e5477;
                                                                let _e5479 = gnd_col;
                                                                let _e5480 = sky_col;
                                                                let _e5484 = ibl_amb;
                                                                let _e5488 = frame;
                                                                let _e5494 = frame;
                                                                let _e5499 = sun_col;
                                                                let _e5503 = road_sun_align;
                                                                road_env_col = mix((((mix(_e5479, _e5480, vec3(0.58f)) * _e5484) * 1.05f) + (_e5488.fog_color.xyz * 0.2f)), max((_e5494.fog_scatter.xyz * 1.35f), (_e5499 * 0.85f)), vec3(_e5503));
                                                                let _e5508 = nv_road;
                                                                omv_rd = (1f - _e5508);
                                                                let _e5511 = omv_rd;
                                                                let _e5512 = omv_rd;
                                                                omv_rd2_ = (_e5511 * _e5512);
                                                                let _e5517 = omv_rd2_;
                                                                let _e5518 = omv_rd2_;
                                                                let _e5522 = road_layer_spec;
                                                                let _e5524 = road_spec_mod;
                                                                let _e5528 = shade;
                                                                let _e5531 = ao;
                                                                let _e5533 = road_day;
                                                                road_env_fres = ((((((0.02f + (0.13f * (_e5517 * _e5518))) * _e5522) * _e5524) * mix(0.2f, 1f, _e5528)) * _e5531) * _e5533);
                                                                let _e5536 = colour_4;
                                                                let _e5537 = road_env_col;
                                                                let _e5538 = road_env_fres;
                                                                let _e5540 = draw;
                                                                colour_4 = (_e5536 + ((_e5537 * _e5538) * _e5540.up.w));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e5549 = refl_strength;
                                                let _e5553 = flags;
                                                if (((kWorldPassMode != 2i) && (_e5549 > 0.01f)) && ((_e5553 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e5560 = spec_mask;
                                                        refl_mask = mix(0.75f, 1f, sqrt(clamp(_e5560, 0f, 1f)));
                                                        let _e5566 = is_road_pix;
                                                        if (kEnableSsr && !(_e5566)) {
                                                            let _e5571 = refl_mask;
                                                            surf_gloss = clamp((0.32f + (0.36f * _e5571)), 0.3f, 0.68f);
                                                        }
                                                        let _e5577 = n_16;
                                                        let _e5578 = view;
                                                        nv_r = clamp(dot(_e5577, _e5578), 0f, 1f);
                                                        let _e5584 = view;
                                                        let _e5586 = n_16;
                                                        r_dir_1 = reflect(-(_e5584), _e5586);
                                                        let _e5589 = r_dir_1;
                                                        let _e5590 = up_10;
                                                        r_up_1 = dot(_e5589, _e5590);
                                                        let _e5593 = r_up_1;
                                                        if (_e5593 < 0.04f) {
                                                            let _e5596 = r_dir_1;
                                                            let _e5597 = up_10;
                                                            let _e5599 = r_up_1;
                                                            r_dir_1 = normalize((_e5596 + (_e5597 * (0.04f - _e5599))));
                                                        }
                                                        let _e5606 = refl_strength;
                                                        refl_mip = mix(2.5f, 1.2f, clamp((_e5606 * 0.45f), 0f, 1f));
                                                        let _e5614 = frame;
                                                        if (_e5614.shadow_far_bias.z > 0.5f) {
                                                            let _e5619 = r_dir_1;
                                                            let _e5620 = render_to_game_dir(_e5619);
                                                            let _e5621 = refl_mip;
                                                            let _e5622 = textureSampleLevel(environment_tex, environment_smp, _e5620, _e5621);
                                                            let _e5625 = sanitize_hdr(_e5622.xyz, 32f);
                                                            local_86 = _e5625;
                                                        } else {
                                                            let _e5626 = gnd_col;
                                                            let _e5627 = sky_col;
                                                            let _e5631 = r_dir_1;
                                                            let _e5632 = up_10;
                                                            let _e5637 = ibl_amb;
                                                            local_86 = (mix(_e5626, _e5627, vec3(smoothstep(-0.08f, 0.35f, dot(_e5631, _e5632)))) * _e5637);
                                                        }
                                                        let _e5640 = local_86;
                                                        env_refl = _e5640;
                                                        let _e5642 = n_16;
                                                        let _e5643 = up_10;
                                                        up_fac = clamp(((dot(_e5642, _e5643) * 0.5f) + 0.5f), 0f, 1f);
                                                        let _e5653 = gnd_col;
                                                        let _e5654 = sky_col;
                                                        let _e5657 = up_fac;
                                                        let _e5662 = ibl_amb;
                                                        bounce_floor = ((mix(_e5653, _e5654, vec3((0.25f + (0.55f * _e5657)))) * _e5662) * 0.72f);
                                                        let _e5667 = env_refl;
                                                        let _e5668 = bounce_floor;
                                                        env_refl = max(_e5667, _e5668);
                                                        let _e5671 = nv_r;
                                                        omv_r = (1f - _e5671);
                                                        let _e5676 = omv_r;
                                                        let _e5677 = omv_r;
                                                        let _e5679 = omv_r;
                                                        let _e5683 = refl_mask;
                                                        let _e5685 = refl_strength;
                                                        fres_refl = (((0.15f + (0.65f * ((_e5676 * _e5677) * _e5679))) * _e5683) * clamp((_e5685 * 0.42f), 0.18f, 0.88f));
                                                        let _e5693 = hemi_amb;
                                                        let _e5696 = up_fac;
                                                        let _e5700 = refl_mask;
                                                        satin_sheen = ((_e5693 * (0.07f + (0.08f * _e5696))) * _e5700);
                                                        let _e5703 = colour_4;
                                                        let _e5704 = env_refl;
                                                        let _e5705 = fres_refl;
                                                        let _e5709 = shade;
                                                        let _e5712 = satin_sheen;
                                                        let _e5714 = ao;
                                                        let _e5716 = draw;
                                                        colour_4 = (_e5703 + (((((_e5704 * _e5705) * mix(0.62f, 1f, _e5709)) + _e5712) * _e5714) * _e5716.up.w));
                                                    }
                                                }
                                                let _e5721 = ndl;
                                                let _e5724 = flags;
                                                if ((_e5721 > 0f) && ((_e5724 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e5729 = n_16;
                                                        n_hp = _e5729;
                                                        let _e5731 = view;
                                                        v_hp = _e5731;
                                                        let _e5733 = sun_8;
                                                        s_hp = _e5733;
                                                        let _e5735 = v_hp;
                                                        let _e5736 = s_hp;
                                                        let _e5737 = safe_half_vec(_e5735, _e5736);
                                                        h_v = _e5737;
                                                        let _e5739 = n_hp;
                                                        let _e5740 = v_hp;
                                                        nv_s = clamp(dot(_e5739, _e5740), 0f, 1f);
                                                        let _e5747 = nv_s;
                                                        omv_s = (1f - _e5747);
                                                        let _e5750 = omv_s;
                                                        let _e5751 = omv_s;
                                                        omv_s2_ = (_e5750 * _e5751);
                                                        let _e5754 = is_road_pix;
                                                        if _e5754 {
                                                            {
                                                                let _e5759 = flags;
                                                                if ((_e5759 & 16400u) == 0u) {
                                                                    {
                                                                        let _e5766 = draw;
                                                                        rp = unpack2x16float(bitcast<u32>(_e5766.params.w));
                                                                        let _e5772 = rp;
                                                                        let _e5776 = rp;
                                                                        let _e5781 = rp;
                                                                        let _e5786 = rp;
                                                                        if ((((_e5772.x > 0.01f) && (_e5776.x <= 4f)) && (_e5781.y >= 4f)) && (_e5786.y <= 256f)) {
                                                                            {
                                                                                let _e5791 = rp;
                                                                                road_spec_scale = _e5791.x;
                                                                                let _e5793 = rp;
                                                                                road_gloss = _e5793.y;
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                                if kMobileFast {
                                                                    local_87 = 48f;
                                                                } else {
                                                                    local_87 = 96f;
                                                                }
                                                                let _e5798 = local_87;
                                                                let _e5800 = eye_dist;
                                                                aa_gloss_cap = mix(_e5798, 18f, clamp((_e5800 / 90f), 0f, 1f));
                                                                let _e5808 = road_gloss;
                                                                let _e5809 = road_layer_gloss;
                                                                let _e5813 = aa_gloss_cap;
                                                                eff_gloss = min(max((_e5808 * _e5809), 6f), _e5813);
                                                                if kMobileFast {
                                                                    let _e5818 = omv_s2_;
                                                                    let _e5819 = omv_s2_;
                                                                    local_88 = (_e5818 * _e5819);
                                                                } else {
                                                                    let _e5821 = omv_s;
                                                                    local_88 = pow(_e5821, 3.5f);
                                                                }
                                                                let _e5825 = local_88;
                                                                fres_r = (0.05f + (0.42f * _e5825));
                                                                let _e5829 = n_hp;
                                                                let _e5830 = h_v;
                                                                nh_r = clamp(dot(_e5829, _e5830), 0f, 1f);
                                                                let _e5836 = nh_r;
                                                                let _e5837 = nh_r;
                                                                nh_r2_ = (_e5836 * _e5837);
                                                                let _e5842 = ndl;
                                                                let _e5846 = ndl;
                                                                road_sun_vis = (smoothstep(0f, 0.14f, _e5842) * mix(0.55f, 1f, _e5846));
                                                                if kMobileFast {
                                                                    let _e5850 = nh_r2_;
                                                                    let _e5851 = nh_r2_;
                                                                    local_89 = (_e5850 * _e5851);
                                                                } else {
                                                                    let _e5853 = nh_r;
                                                                    let _e5854 = eff_gloss;
                                                                    let _e5859 = safe_spec_pow(_e5853, max((_e5854 * 0.18f), 3.5f));
                                                                    local_89 = _e5859;
                                                                }
                                                                let _e5861 = local_89;
                                                                broad_spec = _e5861;
                                                                let _e5863 = nh_r;
                                                                let _e5864 = eff_gloss;
                                                                let _e5865 = safe_spec_pow(_e5863, _e5864);
                                                                let _e5868 = broad_spec;
                                                                let _e5872 = road_spec_scale;
                                                                let _e5876 = road_layer_spec;
                                                                let _e5878 = fres_r;
                                                                let _e5880 = spec_mask;
                                                                let _e5882 = road_spec_mod;
                                                                let _e5884 = road_sun_vis;
                                                                let _e5886 = shade;
                                                                spec_r = (((((((((_e5865 * 0.68f) + (_e5868 * 0.26f)) * (_e5872 / 0.72f)) * _e5876) * _e5878) * _e5880) * _e5882) * _e5884) * _e5886);
                                                                let _e5889 = spec_r;
                                                                if kMobileFast {
                                                                    local_90 = 1.15f;
                                                                } else {
                                                                    local_90 = 2.2f;
                                                                }
                                                                let _e5893 = local_90;
                                                                spec_r = min(_e5889, _e5893);
                                                                let _e5895 = colour_4;
                                                                let _e5896 = sun_col;
                                                                let _e5897 = spec_r;
                                                                let _e5900 = draw;
                                                                colour_4 = (_e5895 + ((_e5896 * f32(_e5897)) * _e5900.up.w));
                                                            }
                                                        } else {
                                                            let _e5907 = refl_strength;
                                                            if ((kWorldPassMode != 2i) && (_e5907 > 0.01f)) {
                                                                {
                                                                    let _e5911 = n_hp;
                                                                    let _e5912 = h_v;
                                                                    nh_g = clamp(dot(_e5911, _e5912), 0f, 1f);
                                                                    let _e5920 = omv_s2_;
                                                                    let _e5921 = omv_s;
                                                                    fres_g = (0.14f + (0.48f * (_e5920 * _e5921)));
                                                                    let _e5926 = nh_g;
                                                                    let _e5928 = safe_spec_pow(_e5926, 6.5f);
                                                                    let _e5931 = nh_g;
                                                                    let _e5933 = safe_spec_pow(_e5931, 36f);
                                                                    let _e5937 = fres_g;
                                                                    let _e5939 = refl_mask;
                                                                    let _e5941 = ndl;
                                                                    let _e5943 = shade;
                                                                    spec_g = ((((((_e5928 * 0.42f) + (_e5933 * 0.48f)) * _e5937) * _e5939) * _e5941) * _e5943);
                                                                    let _e5946 = colour_4;
                                                                    let _e5947 = sun_col;
                                                                    let _e5948 = spec_g;
                                                                    let _e5951 = draw;
                                                                    colour_4 = (_e5946 + ((_e5947 * f32(_e5948)) * _e5951.up.w));
                                                                }
                                                            } else {
                                                                let _e5956 = has_real_spec;
                                                                if _e5956 {
                                                                    {
                                                                        let _e5958 = t_1;
                                                                        inv_bt = (1f / max(_e5958.z, 0.02f));
                                                                        let _e5966 = t_1;
                                                                        let _e5968 = inv_bt;
                                                                        let _e5973 = t_1;
                                                                        let _e5975 = inv_bt;
                                                                        let _e5982 = t_1;
                                                                        let _e5984 = t_1;
                                                                        ochre_t = ((smoothstep(1.3f, 1.85f, (_e5966.x * _e5968)) * smoothstep(1.1f, 1.42f, (_e5973.y * _e5975))) * (1f - smoothstep(1.75f, 2.35f, (_e5982.x / max(_e5984.y, 0.02f)))));
                                                                        let _e5995 = ochre_t;
                                                                        matte_soil = mix(1f, 0.52f, _e5995);
                                                                        let _e6000 = layer_b_w;
                                                                        let _e6004 = layer_c_w;
                                                                        let _e6007 = matte_soil;
                                                                        terrain_layer_spec = ((mix(1f, 0.5f, _e6000) * mix(1f, 0.36f, _e6004)) * _e6007);
                                                                        let _e6012 = layer_b_w;
                                                                        let _e6015 = layer_c_w;
                                                                        let _e6025 = ochre_t;
                                                                        terrain_layer_gloss = (mix(14f, 8f, clamp(((_e6012 * 0.72f) + (_e6015 * 0.88f)), 0f, 1f)) * mix(1f, 0.45f, _e6025));
                                                                        if kEnableSsr {
                                                                            let _e6031 = spec_mask;
                                                                            let _e6034 = terrain_layer_spec;
                                                                            surf_gloss = clamp(((0.05f + (0.08f * _e6031)) * _e6034), 0f, 0.13f);
                                                                        }
                                                                        let _e6041 = omv_s2_;
                                                                        let _e6042 = omv_s2_;
                                                                        fres = (0.03f + (0.12f * (_e6041 * _e6042)));
                                                                        let _e6047 = n_hp;
                                                                        let _e6048 = h_v;
                                                                        let _e6050 = terrain_layer_gloss;
                                                                        let _e6051 = safe_spec_pow(dot(_e6047, _e6048), _e6050);
                                                                        let _e6052 = fres;
                                                                        let _e6054 = spec_mask;
                                                                        let _e6056 = terrain_layer_spec;
                                                                        let _e6058 = ndl;
                                                                        let _e6060 = shade;
                                                                        spec = ((((((_e6051 * _e6052) * _e6054) * _e6056) * _e6058) * _e6060) * 0.22f);
                                                                        let _e6065 = colour_4;
                                                                        let _e6066 = sun_col;
                                                                        let _e6067 = spec;
                                                                        let _e6070 = draw;
                                                                        colour_4 = (_e6065 + ((_e6066 * f32(_e6067)) * _e6070.up.w));
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                if kMobileFast {
                                                    if (kWorldPassMode == 2i) {
                                                        local_91 = 2i;
                                                    } else {
                                                        local_91 = 4i;
                                                    }
                                                    let _e6080 = local_91;
                                                    local_92 = _e6080;
                                                } else {
                                                    local_92 = 24i;
                                                }
                                                let _e6083 = local_92;
                                                hl_cap = _e6083;
                                                let _e6085 = headlights;
                                                let _e6091 = hl_cap;
                                                hl_count = min(i32((_e6085.count_night.x + 0.5f)), _e6091);
                                                let _e6094 = headlights;
                                                hl_night = _e6094.count_night.y;
                                                if (kWorldPassMode == 2i) {
                                                    local_93 = 42f;
                                                } else {
                                                    local_93 = 75f;
                                                }
                                                let _e6103 = local_93;
                                                hl_max_dist = _e6103;
                                                let _e6108 = hl_count;
                                                let _e6112 = hl_night;
                                                if kMobileFast {
                                                    local_94 = 0.02f;
                                                } else {
                                                    local_94 = 0.004f;
                                                }
                                                let _e6116 = local_94;
                                                let _e6120 = eye_dist;
                                                let _e6121 = hl_max_dist;
                                                let _e6123 = flags;
                                                if ((((!(kEnvProbe) && !(kWorldDayOnly)) && (_e6108 > 0i)) && (_e6112 > _e6116)) && (!(kMobileFast) || ((_e6120 < _e6121) && ((_e6123 & kFlagBillboard) == 0u)))) {
                                                    {
                                                        loop {
                                                            let _e6135 = i_6;
                                                            let _e6136 = hl_count;
                                                            if !((_e6135 < _e6136)) {
                                                                break;
                                                            }
                                                            {
                                                                let _e6142 = i_6;
                                                                let _e6145 = headlights.beams[_e6142];
                                                                origin_2 = _e6145.origin_range.xyz;
                                                                let _e6149 = i_6;
                                                                let _e6152 = headlights.beams[_e6149];
                                                                range_2 = _e6152.origin_range.w;
                                                                let _e6156 = v_position_1;
                                                                let _e6157 = origin_2;
                                                                to_p_2 = (_e6156 - _e6157);
                                                                let _e6160 = to_p_2;
                                                                let _e6161 = to_p_2;
                                                                d2_2 = dot(_e6160, _e6161);
                                                                let _e6164 = d2_2;
                                                                let _e6165 = range_2;
                                                                let _e6166 = range_2;
                                                                let _e6169 = d2_2;
                                                                if ((_e6164 >= (_e6165 * _e6166)) || (_e6169 < 0.04f)) {
                                                                    continue;
                                                                }
                                                                let _e6173 = i_6;
                                                                let _e6176 = headlights.beams[_e6173];
                                                                bdir_1 = _e6176.dir_power.xyz;
                                                                let _e6180 = to_p_2;
                                                                let _e6181 = bdir_1;
                                                                fwd_dot = dot(_e6180, _e6181);
                                                                let _e6184 = fwd_dot;
                                                                if (_e6184 <= 0.15f) {
                                                                    continue;
                                                                }
                                                                let _e6187 = i_6;
                                                                let _e6190 = headlights.beams[_e6187];
                                                                let _e6192 = v_position_1;
                                                                c_16 = (_e6190.proj * vec4<f32>(_e6192.x, _e6192.y, _e6192.z, 1f));
                                                                let _e6200 = c_16;
                                                                if (_e6200.w <= 0.05f) {
                                                                    continue;
                                                                }
                                                                let _e6204 = c_16;
                                                                let _e6206 = c_16;
                                                                buv_2 = (((_e6204.xy / vec2(_e6206.w)) * 0.5f) + vec2(0.5f));
                                                                let _e6216 = buv_2;
                                                                let _e6220 = buv_2;
                                                                let _e6225 = buv_2;
                                                                let _e6230 = buv_2;
                                                                if ((((_e6216.x <= 0f) || (_e6220.x >= 1f)) || (_e6225.y <= 0f)) || (_e6230.y >= 1f)) {
                                                                    continue;
                                                                }
                                                                let _e6235 = buv_2;
                                                                let _e6236 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e6235);
                                                                ck_2 = _e6236;
                                                                let _e6238 = ck_2;
                                                                let _e6240 = ck_2;
                                                                let _e6243 = ck_2;
                                                                let _e6246 = ck_2;
                                                                pattern_1 = (max(max(_e6238.x, _e6240.y), _e6243.z) * max(_e6246.w, 0.25f));
                                                                let _e6252 = d2_2;
                                                                dist_2 = sqrt(_e6252);
                                                                let _e6256 = dist_2;
                                                                let _e6257 = range_2;
                                                                att_2 = pow(clamp((1f - (_e6256 / _e6257)), 0f, 1f), 1.42f);
                                                                let _e6268 = buv_2;
                                                                let _e6274 = buv_2;
                                                                let _e6281 = buv_2;
                                                                let _e6288 = buv_2;
                                                                edge_2 = (((smoothstep(0f, 0.16f, _e6268.x) * (1f - smoothstep(0.84f, 1f, _e6274.x))) * smoothstep(0f, 0.14f, _e6281.y)) * (1f - smoothstep(0.86f, 1f, _e6288.y)));
                                                                let _e6294 = n_16;
                                                                let _e6295 = to_p_2;
                                                                let _e6297 = dist_2;
                                                                nl_hl_2 = dot(_e6294, vec3<f32>((-(_e6295) / vec3(_e6297))));
                                                                let _e6306 = nl_hl_2;
                                                                let _e6310 = nl_hl_2;
                                                                facing_2 = (smoothstep(-0.05f, 0.04f, _e6306) * mix(0.32f, 1f, clamp(_e6310, 0f, 1f)));
                                                                let _e6317 = hl_sum;
                                                                let _e6318 = i_6;
                                                                let _e6321 = headlights.beams[_e6318];
                                                                let _e6329 = pattern_1;
                                                                let _e6331 = att_2;
                                                                let _e6333 = edge_2;
                                                                let _e6335 = facing_2;
                                                                let _e6337 = i_6;
                                                                let _e6340 = headlights.beams[_e6337];
                                                                hl_sum = (_e6317 + ((((((_e6321.color.xyz * vec3<f32>(1f, 0.98f, 0.94f)) * _e6329) * _e6331) * _e6333) * _e6335) * _e6340.dir_power.w));
                                                            }
                                                            continuing {
                                                                let _e6139 = i_6;
                                                                i_6 = (_e6139 + 1i);
                                                            }
                                                        }
                                                        let _e6345 = hl_sum;
                                                        let _e6348 = hl_sum;
                                                        hl_sum = (_e6345 / (vec3(1f) + (_e6348 * 0.14f)));
                                                        let _e6353 = is_road_pix;
                                                        if _e6353 {
                                                            let _e6354 = hl_sum;
                                                            let _e6356 = road_layer_spec;
                                                            let _e6358 = road_spec_mod;
                                                            let _e6360 = spec_mask;
                                                            local_95 = (_e6354 * (((0.12f * _e6356) * _e6358) * max(_e6360, 0.35f)));
                                                        } else {
                                                            local_95 = vec3(0f);
                                                        }
                                                        let _e6368 = local_95;
                                                        hl_road_spec = _e6368;
                                                        let _e6370 = colour_4;
                                                        let _e6371 = albedo_shaded;
                                                        let _e6372 = hl_sum;
                                                        let _e6374 = hl_road_spec;
                                                        let _e6376 = hl_night;
                                                        let _e6378 = draw;
                                                        colour_4 = (_e6370 + ((((_e6371 * _e6372) + _e6374) * _e6376) * _e6378.up.w));
                                                    }
                                                }
                                                if kMobileFast {
                                                    local_96 = 2i;
                                                } else {
                                                    local_96 = 6i;
                                                }
                                                let _e6386 = local_96;
                                                dyn_cap = _e6386;
                                                let _e6388 = frame;
                                                let _e6395 = dyn_cap;
                                                dyn_count = clamp(i32((_e6388.dyn_light_meta.x + 0.5f)), 0i, _e6395);
                                                let _e6401 = dyn_count;
                                                let _e6405 = flags;
                                                if (((!(kEnvProbe) && !(kWorldDayOnly)) && (_e6401 > 0i)) && ((_e6405 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e6416 = is_road_pix;
                                                        if _e6416 {
                                                            local_97 = 24f;
                                                        } else {
                                                            local_97 = 14f;
                                                        }
                                                        let _e6420 = local_97;
                                                        w_spec_pow = _e6420;
                                                        let _e6422 = is_road_pix;
                                                        if _e6422 {
                                                            let _e6424 = road_layer_spec;
                                                            let _e6426 = road_spec_mod;
                                                            let _e6428 = spec_mask;
                                                            local_100 = (((0.28f * _e6424) * _e6426) * _e6428);
                                                        } else {
                                                            let _e6430 = refl_strength;
                                                            if (_e6430 > 0.01f) {
                                                                let _e6434 = refl_mask;
                                                                local_99 = (0.35f * _e6434);
                                                            } else {
                                                                let _e6436 = has_real_spec;
                                                                if _e6436 {
                                                                    let _e6438 = spec_mask;
                                                                    local_98 = (0.12f * _e6438);
                                                                } else {
                                                                    local_98 = 0f;
                                                                }
                                                                let _e6442 = local_98;
                                                                local_99 = _e6442;
                                                            }
                                                            let _e6444 = local_99;
                                                            local_100 = _e6444;
                                                        }
                                                        let _e6446 = local_100;
                                                        w_spec_gain = _e6446;
                                                        let _e6448 = frame;
                                                        if (_e6448.ground_color.w >= -0.5f) {
                                                            local_101 = 1f;
                                                        } else {
                                                            local_101 = 0f;
                                                        }
                                                        let _e6457 = local_101;
                                                        let _e6460 = up_10;
                                                        let _e6461 = sun_8;
                                                        let _e6466 = frame;
                                                        day_sun_w = ((_e6457 * smoothstep(0.06f, 0.3f, dot(_e6460, _e6461))) * (1f - clamp(_e6466.sky_color.w, 0f, 1f)));
                                                        loop {
                                                            let _e6477 = i_7;
                                                            let _e6478 = dyn_count;
                                                            if !((_e6477 < _e6478)) {
                                                                break;
                                                            }
                                                            {
                                                                let _e6484 = i_7;
                                                                let _e6487 = frame.dyn_light_pos[_e6484];
                                                                lpos = _e6487.xyz;
                                                                let _e6490 = i_7;
                                                                let _e6493 = frame.dyn_light_pos[_e6490];
                                                                radius = max(_e6493.w, 0.5f);
                                                                let _e6498 = lpos;
                                                                let _e6499 = v_position_1;
                                                                to_l = (_e6498 - _e6499);
                                                                let _e6502 = to_l;
                                                                let _e6503 = to_l;
                                                                d2_3 = dot(_e6502, _e6503);
                                                                let _e6506 = radius;
                                                                let _e6507 = radius;
                                                                r2_ = (_e6506 * _e6507);
                                                                let _e6510 = d2_3;
                                                                let _e6511 = r2_;
                                                                let _e6513 = d2_3;
                                                                if ((_e6510 >= _e6511) || (_e6513 < 0.0001f)) {
                                                                    continue;
                                                                }
                                                                let _e6517 = d2_3;
                                                                dist_3 = sqrt(_e6517);
                                                                let _e6520 = to_l;
                                                                let _e6521 = dist_3;
                                                                L = vec3<f32>((_e6520 / vec3(_e6521)));
                                                                let _e6526 = n_16;
                                                                let _e6527 = L;
                                                                ndl_l = max(dot(_e6526, _e6527), 0f);
                                                                let _e6532 = ndl_l;
                                                                if (_e6532 <= 0.001f) {
                                                                    continue;
                                                                }
                                                                let _e6535 = d2_3;
                                                                let _e6536 = r2_;
                                                                ratio = f32((_e6535 / _e6536));
                                                                let _e6541 = ratio;
                                                                let _e6542 = ratio;
                                                                win = clamp((1f - (_e6541 * _e6542)), 0f, 1f);
                                                                let _e6549 = win;
                                                                let _e6550 = win;
                                                                let _e6554 = d2_3;
                                                                att_3 = ((_e6549 * _e6550) / f32((1f + (0.28f * _e6554))));
                                                                let _e6560 = i_7;
                                                                let _e6563 = frame.dyn_light_col[_e6560];
                                                                raw_lc = _e6563.xyz;
                                                                let _e6566 = raw_lc;
                                                                let _e6568 = raw_lc;
                                                                let _e6573 = raw_lc;
                                                                let _e6575 = raw_lc;
                                                                is_red_brake = ((_e6566.x > (_e6568.y * 4.5f)) && (_e6573.x > (_e6575.z * 6f)));
                                                                let _e6582 = is_red_brake;
                                                                if _e6582 {
                                                                    let _e6585 = day_sun_w;
                                                                    local_102 = mix(1f, 0.05f, _e6585);
                                                                } else {
                                                                    let _e6589 = day_sun_w;
                                                                    local_102 = mix(1f, 0.65f, _e6589);
                                                                }
                                                                let _e6592 = local_102;
                                                                dyn_day_atten = _e6592;
                                                                let _e6594 = raw_lc;
                                                                let _e6595 = att_3;
                                                                let _e6596 = dyn_day_atten;
                                                                lcol = (_e6594 * (_e6595 * _e6596));
                                                                let _e6600 = dyn_diff;
                                                                let _e6601 = lcol;
                                                                let _e6602 = ndl_l;
                                                                dyn_diff = (_e6600 + (_e6601 * _e6602));
                                                                let _e6606 = w_spec_gain;
                                                                if (!(kMobileFast) && (_e6606 > 0.005f)) {
                                                                    {
                                                                        let _e6610 = L;
                                                                        let _e6611 = view;
                                                                        let _e6612 = safe_half_vec(_e6610, _e6611);
                                                                        H_l = _e6612;
                                                                        let _e6614 = n_16;
                                                                        let _e6615 = H_l;
                                                                        nh_l = clamp(dot(_e6614, _e6615), 0f, 1f);
                                                                        let _e6621 = i_7;
                                                                        let _e6624 = frame.dyn_light_col[_e6621];
                                                                        spec_s = max(_e6624.w, 0f);
                                                                        let _e6629 = dyn_spec;
                                                                        let _e6630 = lcol;
                                                                        let _e6631 = nh_l;
                                                                        let _e6632 = w_spec_pow;
                                                                        let _e6633 = safe_spec_pow(_e6631, _e6632);
                                                                        let _e6636 = w_spec_gain;
                                                                        let _e6637 = ndl_l;
                                                                        let _e6639 = spec_s;
                                                                        dyn_spec = (_e6629 + ((_e6630 * f32(_e6633)) * ((_e6636 * _e6637) * _e6639)));
                                                                    }
                                                                }
                                                            }
                                                            continuing {
                                                                let _e6481 = i_7;
                                                                i_7 = (_e6481 + 1i);
                                                            }
                                                        }
                                                        let _e6643 = colour_4;
                                                        let _e6644 = albedo_shaded;
                                                        let _e6645 = dyn_diff;
                                                        let _e6647 = dyn_spec;
                                                        let _e6649 = ao;
                                                        let _e6651 = draw;
                                                        colour_4 = (_e6643 + ((((_e6644 * _e6645) + _e6647) * _e6649) * _e6651.up.w));
                                                    }
                                                }
                                                let _e6656 = has_em;
                                                if _e6656 {
                                                    {
                                                        let _e6657 = v_emissive_thresh_1;
                                                        let _e6660 = v_emissive_thresh_1;
                                                        let _e6663 = frame;
                                                        lit_flag = smoothstep((_e6657 - 0.04f), (_e6660 + 0.04f), _e6663.sky_color.w);
                                                        let _e6668 = lit_flag;
                                                        let _e6669 = emissive_force;
                                                        em_gain = max(_e6668, _e6669);
                                                        let _e6672 = em_gain;
                                                        if (_e6672 > 0.002f) {
                                                            {
                                                                let _e6675 = v_uv0_1;
                                                                let _e6676 = draw;
                                                                em_uv_1 = (_e6675 * _e6676.tint.xy);
                                                                let _e6681 = has_lm;
                                                                if _e6681 {
                                                                    let _e6682 = em_uv_1;
                                                                    let _e6683 = textureSample(layer_c_tex, layer_c_smp, _e6682);
                                                                    local_103 = _e6683.xyz;
                                                                } else {
                                                                    let _e6685 = em_uv_1;
                                                                    let _e6686 = textureSample(light_map_tex, light_map_smp, _e6685);
                                                                    local_103 = _e6686.xyz;
                                                                }
                                                                let _e6689 = local_103;
                                                                em_1 = _e6689;
                                                                let _e6691 = colour_4;
                                                                let _e6692 = em_1;
                                                                let _e6693 = em_gain;
                                                                let _e6697 = draw;
                                                                colour_4 = (_e6691 + (((_e6692 * _e6693) * 1.6f) * _e6697.up.w));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e6706 = frame;
                                                let _e6713 = has_lm;
                                                let _e6714 = has_em;
                                                if (((!(kWorldDayOnly) && (kWorldPassMode != 2i)) && (_e6706.ground_color.w < -0.5f)) && (_e6713 || _e6714)) {
                                                    {
                                                        let _e6717 = draw;
                                                        ip = unpack2x16float(bitcast<u32>(_e6717.params.w));
                                                        let _e6723 = frame;
                                                        amb = _e6723.ambient_color.xyz;
                                                        let _e6727 = has_lm;
                                                        if _e6727 {
                                                            {
                                                                let _e6728 = flags;
                                                                if ((_e6728 & kFlagAoMap) != 0u) {
                                                                    let _e6732 = v_uv2_1;
                                                                    let _e6733 = textureSample(ao_map_tex, ao_map_smp, _e6732);
                                                                    local_104 = _e6733.y;
                                                                } else {
                                                                    local_104 = 1f;
                                                                }
                                                                let _e6737 = local_104;
                                                                ao_i = _e6737;
                                                                let _e6739 = t_1;
                                                                let _e6741 = ip;
                                                                let _e6744 = v_uv2_1;
                                                                let _e6745 = sample_light_map_clamp(_e6744);
                                                                let _e6747 = ao_i;
                                                                let _e6750 = amb;
                                                                colour_4 = ((_e6739.xyz * _e6741.x) * (_e6745.xyz + ((_e6747 + 0.05f) * _e6750)));
                                                                let _e6754 = has_em;
                                                                if _e6754 {
                                                                    let _e6755 = colour_4;
                                                                    let _e6756 = v_uv0_1;
                                                                    let _e6757 = draw;
                                                                    let _e6761 = textureSample(layer_c_tex, layer_c_smp, (_e6756 * _e6757.tint.xy));
                                                                    let _e6763 = ip;
                                                                    colour_4 = (_e6755 + (_e6761.xyz * _e6763.x));
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e6767 = t_1;
                                                                let _e6769 = ip;
                                                                let _e6772 = amb;
                                                                let _e6774 = v_uv0_1;
                                                                let _e6775 = draw;
                                                                let _e6779 = textureSample(light_map_tex, light_map_smp, (_e6774 * _e6775.tint.xy));
                                                                let _e6781 = ip;
                                                                colour_4 = (((_e6767.xyz * _e6769.x) * _e6772) + (_e6779.xyz * _e6781.x));
                                                            }
                                                        }
                                                        let _e6785 = colour_4;
                                                        let _e6786 = draw;
                                                        colour_4 = (_e6785 * _e6786.up.w);
                                                    }
                                                }
                                                let _e6790 = colour_4;
                                                let _e6791 = eye_dist;
                                                let _e6792 = view;
                                                let _e6794 = up_10;
                                                let _e6795 = sun_8;
                                                let _e6796 = apply_haze_dir(_e6790, _e6791, -(_e6792), _e6794, _e6795);
                                                colour_4 = _e6796;
                                                let _e6803 = blend_2;
                                                if ((kWorldPassMode == 2i) || ((kWorldPassMode == 3i) && (_e6803 == kCoverage))) {
                                                    {
                                                        let _e6807 = a2c_alpha;
                                                        alpha = _e6807;
                                                    }
                                                } else {
                                                    let _e6813 = blend_2;
                                                    if (((kWorldPassMode == 3i) || (kWorldPassMode == 5i)) && (_e6813 == kAlpha)) {
                                                        {
                                                            let _e6816 = flags;
                                                            let _e6820 = flags;
                                                            if (((_e6816 & kFlagVertexFade) != 0u) && ((_e6820 & kFlagDecalNoise) != 0u)) {
                                                                {
                                                                    let _e6825 = draw;
                                                                    c4_ = unpack2x16float(bitcast<u32>(_e6825.params.w));
                                                                    let _e6831 = v_uv0_1;
                                                                    let _e6832 = draw;
                                                                    let _e6836 = textureSample(splat_map_tex, splat_map_smp, (_e6831 * _e6832.tint.zw));
                                                                    mask_s = _e6836;
                                                                    let _e6838 = c4_;
                                                                    if (_e6838.y < 0f) {
                                                                        {
                                                                            let _e6842 = mask_s;
                                                                            if (_e6842.w < 0.99f) {
                                                                                let _e6846 = mask_s;
                                                                                local_105 = _e6846.w;
                                                                            } else {
                                                                                let _e6848 = mask_s;
                                                                                local_105 = dot(_e6848.xyz, vec3(0.3333f));
                                                                            }
                                                                            let _e6854 = local_105;
                                                                            mask_val = _e6854;
                                                                            let _e6856 = t_1;
                                                                            let _e6858 = mask_val;
                                                                            let _e6862 = v_colour_1;
                                                                            alpha = ((_e6856.w * _e6858) * smoothstep(0.02f, 0.98f, clamp(_e6862.w, 0f, 1f)));
                                                                        }
                                                                    } else {
                                                                        {
                                                                            let _e6869 = mask_s;
                                                                            if (_e6869.w < 0.99f) {
                                                                                let _e6873 = mask_s;
                                                                                local_106 = _e6873.w;
                                                                            } else {
                                                                                let _e6875 = mask_s;
                                                                                local_106 = dot(_e6875.xyz, vec3(0.3333f));
                                                                            }
                                                                            let _e6881 = local_106;
                                                                            noise_v = _e6881;
                                                                            let _e6883 = c4_;
                                                                            gain = min(abs(_e6883.x), 3.5f);
                                                                            let _e6889 = c4_;
                                                                            namp = min(abs(_e6889.y), 2.5f);
                                                                            let _e6896 = gain;
                                                                            let _e6897 = v_colour_1;
                                                                            let _e6903 = namp;
                                                                            let _e6904 = noise_v;
                                                                            fade = clamp(((0.5f + (_e6896 * (_e6897.w - 0.5f))) - (_e6903 * (_e6904 - 0.5f))), 0f, 1f);
                                                                            let _e6913 = t_1;
                                                                            let _e6915 = fade;
                                                                            alpha = (_e6913.w * _e6915);
                                                                        }
                                                                    }
                                                                }
                                                            } else {
                                                                let _e6917 = flags;
                                                                if ((_e6917 & kFlagRoad) != 0u) {
                                                                    {
                                                                        let _e6922 = v_colour_1;
                                                                        let _e6931 = eye_dist;
                                                                        alpha = ((1f - clamp(_e6922.z, 0f, 1f)) * (1f - smoothstep(100f, 200f, f32(_e6931))));
                                                                    }
                                                                } else {
                                                                    let _e6936 = flags;
                                                                    if ((_e6936 & kFlagVertexLit) != 0u) {
                                                                        {
                                                                            let _e6940 = t_1;
                                                                            alpha = clamp(_e6940.w, 0f, 1f);
                                                                        }
                                                                    } else {
                                                                        {
                                                                            let _e6945 = t_1;
                                                                            let _e6947 = flags;
                                                                            if ((_e6947 & kFlagVertexFade) != 0u) {
                                                                                let _e6951 = v_colour_1;
                                                                                local_107 = _e6951.x;
                                                                            } else {
                                                                                let _e6953 = v_colour_1;
                                                                                local_107 = _e6953.w;
                                                                            }
                                                                            let _e6956 = local_107;
                                                                            alpha = (_e6945.w * _e6956);
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e6958 = colour_4;
                                                let _e6959 = out_rgb(_e6958);
                                                encoded_2 = _e6959;
                                                let _e6961 = blend_2;
                                                if (_e6961 == kAlpha) {
                                                    {
                                                        let _e6963 = encoded_2;
                                                        let _e6964 = alpha;
                                                        let _e6965 = (_e6963 * _e6964);
                                                        let _e6966 = alpha;
                                                        out_color = vec4<f32>(_e6965.x, _e6965.y, _e6965.z, _e6966);
                                                        return;
                                                    }
                                                } else {
                                                    let _e6971 = blend_2;
                                                    if ((_e6971 == kOpaque) && kLinearOut) {
                                                        {
                                                            let _e6974 = encoded_2;
                                                            let _e6975 = surf_gloss;
                                                            out_color = vec4<f32>(_e6974.x, _e6974.y, _e6974.z, _e6975);
                                                            return;
                                                        }
                                                    } else {
                                                        {
                                                            let _e6980 = encoded_2;
                                                            let _e6981 = alpha;
                                                            out_color = vec4<f32>(_e6980.x, _e6980.y, _e6980.z, _e6981);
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
    let _e298 = out_color;
    return FragmentOutput(_e298);
}
