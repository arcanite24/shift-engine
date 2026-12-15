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
    blend_2 = (u32((_e199.params.x + 0.5f)) & 3u);
    let _e208 = draw;
    flags = u32(round(_e208.params.y));
    let _e222 = flags;
    need_quad_uv_deriv = (((kWorldPassMode != 4i) && !((kMobileFast && (kWorldPassMode == 2i)))) && (!(kMobileFast) || ((_e222 & 561152u) != 0u)));
    let _e242 = flags;
    need_quad_pos_deriv = (((kWorldPassMode != 4i) && !((kMobileFast && (kWorldPassMode == 2i)))) && (!(kMobileFast) || ((_e242 & kFlagNormalMap) != 0u)));
    let _e249 = need_quad_pos_deriv;
    if _e249 {
        let _e250 = v_position_1;
        let _e251 = dpdx(_e250);
        local_19 = _e251;
    } else {
        local_19 = vec3(0f);
    }
    let _e255 = local_19;
    dp1_quad = _e255;
    let _e257 = need_quad_pos_deriv;
    if _e257 {
        let _e258 = v_position_1;
        let _e259 = dpdy(_e258);
        local_20 = _e259;
    } else {
        local_20 = vec3(0f);
    }
    let _e263 = local_20;
    dp2_quad = _e263;
    let _e265 = need_quad_uv_deriv;
    if _e265 {
        let _e266 = v_uv0_1;
        let _e267 = dpdx(_e266);
        local_21 = _e267;
    } else {
        local_21 = vec2(0f);
    }
    let _e271 = local_21;
    uv0_dx_quad = _e271;
    let _e273 = need_quad_uv_deriv;
    if _e273 {
        let _e274 = v_uv0_1;
        let _e275 = dpdy(_e274);
        local_22 = _e275;
    } else {
        local_22 = vec2(0f);
    }
    let _e279 = local_22;
    uv0_dy_quad = _e279;
    let _e289 = flags;
    if ((((kWorldPassMode != 2i) && (kWorldPassMode != 4i)) && (kWorldPassMode != 5i)) && ((_e289 & kFlagSky) != 0u)) {
        {
            let _e294 = v_position_1;
            let _e296 = draw;
            let _e300 = draw;
            let _e304 = sky_colour(normalize(_e294), normalize(_e296.up.xyz), normalize(_e300.sun.xyz));
            let _e305 = sky_grade(_e304);
            let _e306 = out_rgb(_e305);
            out_color = vec4<f32>(_e306.x, _e306.y, _e306.z, 1f);
            return;
        }
    } else {
        {
            let _e324 = flags;
            let _e329 = blend_2;
            if ((((kWorldPassMode == 2i) || (kWorldPassMode == 4i)) && ((_e324 & kFlagTextured) != 0u)) && (_e329 == kCoverage)) {
                {
                    let _e332 = v_uv0_1;
                    let _e333 = draw;
                    let _e337 = textureSample(albedo_tex, albedo_smp, (_e332 * _e333.tint.xy));
                    early_cutout_t = _e337;
                    if kMobileFast {
                        {
                            let _e338 = early_cutout_t;
                            if (_e338.w >= 0.85f) {
                                local_23 = 1f;
                            } else {
                                let _e343 = early_cutout_t;
                                local_23 = clamp(((_e343.w - 0.36f) * 8f), 0f, 1f);
                            }
                            let _e353 = local_23;
                            early_a2c_alpha = _e353;
                        }
                    } else {
                        {
                            let _e354 = early_cutout_t;
                            let _e356 = fwidth(_e354.w);
                            a_fw_e = clamp(max(_e356, 0.0001f), 0.015f, 0.16f);
                            let _e363 = early_cutout_t;
                            if (_e363.w >= 0.85f) {
                                local_24 = 1f;
                            } else {
                                let _e368 = early_cutout_t;
                                let _e372 = a_fw_e;
                                local_24 = clamp((((_e368.w - 0.42f) / _e372) + 0.5f), 0f, 1f);
                            }
                            let _e380 = local_24;
                            early_a2c_alpha = _e380;
                        }
                    }
                    let _e381 = flags;
                    let _e385 = early_cutout_t;
                    let _e390 = early_a2c_alpha;
                    if ((((_e381 & kFlagAlphaTest) != 0u) && (_e385.w < 0.42f)) || (_e390 <= 0.004f)) {
                        discard;
                    }
                    have_early_cutout = true;
                }
            }
            let _e395 = draw;
            swap = _e395.sun.w;
            let _e399 = swap;
            let _e402 = swap;
            has_swap_dither = ((_e399 < 1.5f) || (_e402 > 2.5f));
            let _e409 = frame;
            if (_e409.world_fade.y > 0f) {
                {
                    let _e414 = flags;
                    if ((_e414 & kFlagBillboard) != 0u) {
                        {
                            let _e418 = v_fade_1;
                            let _e422 = v_fade_1;
                            has_lod_dither = ((_e418.x < 0.999f) || (_e422.y > 0.001f));
                        }
                    } else {
                        if (kWorldPassMode != 4i) {
                            {
                                let _e429 = flags;
                                if ((_e429 & kFlagLodNear) != 0u) {
                                    {
                                        let _e433 = v_fade_1;
                                        has_lod_dither = (_e433.x > 0.001f);
                                    }
                                } else {
                                    let _e437 = flags;
                                    if ((_e437 & kFlagLodFar) != 0u) {
                                        {
                                            let _e441 = v_fade_1;
                                            let _e445 = v_fade_1;
                                            has_lod_dither = ((_e441.y > 0.001f) || (_e445.x < 0.999f));
                                        }
                                    } else {
                                        let _e450 = flags;
                                        if ((_e450 & kFlagLodOne) != 0u) {
                                            {
                                                let _e454 = v_fade_1;
                                                has_lod_dither = (_e454.y > 0.001f);
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
            let _e458 = has_swap_dither;
            let _e459 = has_lod_dither;
            if (_e458 || _e459) {
                {
                    let _e461 = dither_threshold();
                    door = _e461;
                    let _e463 = swap;
                    if (_e463 < 1.5f) {
                        let _e466 = door;
                        let _e467 = swap;
                        local_25 = (_e466 >= _e467);
                    } else {
                        let _e469 = swap;
                        let _e472 = door;
                        let _e473 = swap;
                        local_25 = ((_e469 > 2.5f) && (_e472 < (_e473 - 3f)));
                    }
                    let _e479 = local_25;
                    if _e479 {
                        discard;
                    }
                    let _e480 = flags;
                    let _e484 = frame;
                    if (((_e480 & kFlagBillboard) != 0u) && (_e484.world_fade.y > 0f)) {
                        {
                            let _e490 = door;
                            let _e491 = v_fade_1;
                            let _e494 = door;
                            let _e495 = v_fade_1;
                            if ((_e490 >= _e491.x) || (_e494 < _e495.y)) {
                                discard;
                            }
                        }
                    } else {
                        let _e501 = flags;
                        let _e511 = frame;
                        if (((kWorldPassMode != 4i) && ((_e501 & 896u) != 0u)) && (_e511.world_fade.y > 0f)) {
                            {
                                let _e517 = v_fade_1;
                                s_6 = _e517.x;
                                let _e520 = v_fade_1;
                                e_4 = _e520.y;
                                let _e523 = flags;
                                if ((_e523 & kFlagLodNear) != 0u) {
                                    let _e527 = door;
                                    let _e528 = s_6;
                                    local_26 = (_e527 < _e528);
                                } else {
                                    let _e530 = door;
                                    let _e531 = e_4;
                                    let _e533 = flags;
                                    let _e537 = door;
                                    let _e538 = s_6;
                                    local_26 = ((_e530 < _e531) || (((_e533 & kFlagLodFar) != 0u) && (_e537 >= _e538)));
                                }
                                let _e543 = local_26;
                                if _e543 {
                                    discard;
                                }
                            }
                        }
                    }
                }
            }
            if (kWorldPassMode == 4i) {
                {
                    let _e546 = draw;
                    bb_up = _e546.up.xyz;
                    let _e550 = draw;
                    bb_sun = _e550.sun.xyz;
                    let _e554 = frame;
                    let _e557 = v_position_1;
                    bb_to_eye = (_e554.eye.xyz - _e557);
                    let _e560 = bb_to_eye;
                    bb_eye_dist = length(_e560);
                    let _e563 = bb_to_eye;
                    let _e564 = bb_eye_dist;
                    bb_view = vec3<f32>((_e563 / vec3(max(_e564, 0.0001f))));
                    let _e571 = v_normal_1;
                    let _e572 = v_normal_1;
                    if (dot(_e571, _e572) > 0.00000001f) {
                        let _e576 = v_normal_1;
                        local_27 = normalize(_e576);
                    } else {
                        let _e578 = bb_up;
                        local_27 = _e578;
                    }
                    let _e580 = local_27;
                    bb_n = _e580;
                    let _e582 = frame;
                    if (_e582.sun_color.w >= 0f) {
                        let _e587 = frame;
                        local_28 = _e587.sun_color.xyz;
                    } else {
                        local_28 = kSunColour;
                    }
                    let _e591 = local_28;
                    bb_sun_col = _e591;
                    let _e593 = frame;
                    if (_e593.sun_color.w >= 0f) {
                        let _e598 = frame;
                        local_29 = _e598.sky_color.xyz;
                    } else {
                        local_29 = kSkyColour;
                    }
                    let _e602 = local_29;
                    bb_sky_col = _e602;
                    let _e604 = frame;
                    if (_e604.sun_color.w >= 0f) {
                        let _e609 = frame;
                        local_30 = _e609.ground_color.xyz;
                    } else {
                        local_30 = kGroundColour;
                    }
                    let _e613 = local_30;
                    bb_gnd_col = _e613;
                    let _e615 = frame;
                    if (_e615.sun_color.w >= 0f) {
                        let _e620 = frame;
                        local_31 = clamp(_e620.sun_color.w, 0f, 1f);
                    } else {
                        let _e626 = frame;
                        local_31 = clamp(_e626.shadow.z, 0f, 1f);
                    }
                    let _e633 = local_31;
                    bb_sh_scale = _e633;
                    let _e635 = early_cutout_t;
                    let _e638 = v_colour_1;
                    bb_albedo = (_e635.xyz * (1.85f * pow(max(_e638.xyz, vec3(0f)), vec3(1.35f))));
                    let _e649 = bb_n;
                    let _e650 = bb_sun;
                    bb_ndl = max(dot(_e649, _e650), 0f);
                    let _e657 = bb_sh_scale;
                    let _e662 = bb_eye_dist;
                    if ((_e657 > 0.001f) && ((!(kMobileFast) || kThreeCascades) || (_e662 < 420f))) {
                        {
                            let _e667 = v_position_1;
                            let _e668 = bb_up;
                            let _e671 = sun_shadow(_e667, _e668, false, true);
                            bb_sv = _e671;
                            let _e675 = bb_sv;
                            bb_raw_sh = mix(0.32f, 1f, _e675);
                        }
                    }
                    let _e678 = bb_raw_sh;
                    let _e679 = bb_sh_scale;
                    bb_shade = mix(1f, _e678, _e679);
                    let _e685 = bb_up;
                    let _e686 = bb_sun;
                    let _e690 = frame;
                    bb_day_bounce = (smoothstep(-0.02f, 0.18f, dot(_e685, _e686)) * (1f - clamp(_e690.sky_color.w, 0f, 1f)));
                    let _e699 = bb_gnd_col;
                    let _e700 = bb_sky_col;
                    let _e703 = bb_n;
                    let _e704 = bb_up;
                    let _e712 = bb_day_bounce;
                    bb_hemi = (mix(_e699, _e700, vec3((0.5f + (0.5f * dot(_e703, _e704))))) * mix(1f, 1.24f, _e712));
                    let _e716 = bb_albedo;
                    let _e717 = bb_sun_col;
                    let _e720 = bb_day_bounce;
                    let _e723 = bb_ndl;
                    let _e725 = bb_shade;
                    let _e727 = bb_hemi;
                    let _e730 = draw;
                    bb_col = ((_e716 * ((((_e717 * mix(1f, 1.36f, _e720)) * _e723) * _e725) + _e727)) * _e730.up.w);
                    let _e737 = bb_up;
                    let _e738 = bb_sun;
                    bb_sss_vis = smoothstep(0.02f, 0.22f, clamp(dot(_e737, _e738), 0f, 1f));
                    let _e745 = bb_sss_vis;
                    if (_e745 > 0.001f) {
                        {
                            let _e748 = bb_view;
                            let _e749 = bb_sun;
                            bb_bsd = clamp(dot(_e748, -(_e749)), 0f, 1f);
                            let _e756 = bb_bsd;
                            bb_bs = pow(_e756, 1.8f);
                            let _e760 = bb_n;
                            let _e762 = bb_sun;
                            bb_rw = clamp(((dot(-(_e760), _e762) * 0.5f) + 0.5f), 0f, 1f);
                            let _e772 = bb_col;
                            let _e773 = bb_albedo;
                            let _e779 = bb_sun_col;
                            let _e781 = bb_bs;
                            let _e784 = bb_rw;
                            let _e791 = bb_shade;
                            let _e795 = bb_sss_vis;
                            let _e798 = draw;
                            bb_col = (_e772 + ((((((_e773 * vec3<f32>(1.26f, 1.08f, 0.74f)) * _e779) * ((_e781 * 0.62f) + (_e784 * 0.38f))) * mix(0.5f, 1f, _e791)) * (0.66f * _e795)) * _e798.up.w));
                        }
                    }
                    let _e803 = bb_col;
                    let _e804 = bb_eye_dist;
                    let _e805 = bb_view;
                    let _e807 = bb_up;
                    let _e808 = bb_sun;
                    let _e809 = apply_haze_dir(_e803, _e804, -(_e805), _e807, _e808);
                    bb_col = _e809;
                    let _e810 = bb_col;
                    let _e811 = out_rgb(_e810);
                    let _e812 = early_a2c_alpha;
                    out_color = vec4<f32>(_e811.x, _e811.y, _e811.z, _e812);
                    return;
                }
            } else {
                if (kMobileFast && (kWorldPassMode == 2i)) {
                    {
                        let _e820 = draw;
                        cov_up = _e820.up.xyz;
                        let _e824 = draw;
                        cov_sun = _e824.sun.xyz;
                        let _e828 = frame;
                        let _e831 = v_position_1;
                        cov_to_eye = (_e828.eye.xyz - _e831);
                        let _e834 = cov_to_eye;
                        cov_eye_dist = length(_e834);
                        let _e837 = cov_to_eye;
                        let _e838 = cov_eye_dist;
                        cov_view = vec3<f32>((_e837 / vec3(max(_e838, 0.0001f))));
                        let _e845 = v_normal_1;
                        let _e846 = v_normal_1;
                        if (dot(_e845, _e846) > 0.00000001f) {
                            let _e850 = v_normal_1;
                            local_32 = normalize(_e850);
                        } else {
                            let _e852 = cov_up;
                            local_32 = _e852;
                        }
                        let _e854 = local_32;
                        cov_n = _e854;
                        let _e856 = cov_n;
                        let _e857 = cov_view;
                        if (dot(_e856, _e857) < 0f) {
                            let _e861 = cov_n;
                            cov_n = -(_e861);
                        }
                        let _e863 = have_early_cutout;
                        if _e863 {
                            let _e864 = early_cutout_t;
                            local_34 = _e864;
                        } else {
                            let _e865 = flags;
                            if ((_e865 & kFlagTextured) != 0u) {
                                let _e869 = v_uv0_1;
                                let _e870 = draw;
                                let _e874 = textureSample(albedo_tex, albedo_smp, (_e869 * _e870.tint.xy));
                                local_33 = _e874;
                            } else {
                                let _e875 = draw;
                                let _e877 = _e875.tint.xyz;
                                local_33 = vec4<f32>(_e877.x, _e877.y, _e877.z, 1f);
                            }
                            let _e884 = local_33;
                            local_34 = _e884;
                        }
                        let _e886 = local_34;
                        cov_t = _e886;
                        let _e888 = flags;
                        if ((_e888 & kFlagVertexLit) != 0u) {
                            {
                                let _e892 = v_colour_1;
                                cvc = max(_e892.xyz, vec3(0f));
                                let _e898 = cov_t;
                                let _e900 = cov_t;
                                let _e902 = cvc;
                                let _e903 = cvc;
                                let _e905 = (_e900.xyz * (_e902 * _e903));
                                cov_t.x = _e905.x;
                                cov_t.y = _e905.y;
                                cov_t.z = _e905.z;
                            }
                        }
                        let _e912 = flags;
                        if ((_e912 & kFlagAoMap) != 0u) {
                            let _e918 = v_uv2_1;
                            let _e919 = textureSample(ao_map_tex, ao_map_smp, _e918);
                            local_35 = (0.05f + (0.95f * _e919.y));
                        } else {
                            local_35 = 1f;
                        }
                        let _e925 = local_35;
                        cov_ao = _e925;
                        let _e927 = frame;
                        if (_e927.sun_color.w >= 0f) {
                            let _e932 = frame;
                            local_36 = _e932.sun_color.xyz;
                        } else {
                            local_36 = kSunColour;
                        }
                        let _e936 = local_36;
                        cov_sun_col = _e936;
                        let _e938 = frame;
                        if (_e938.sun_color.w >= 0f) {
                            let _e943 = frame;
                            local_37 = _e943.sky_color.xyz;
                        } else {
                            local_37 = kSkyColour;
                        }
                        let _e947 = local_37;
                        cov_sky_col = _e947;
                        let _e949 = frame;
                        if (_e949.sun_color.w >= 0f) {
                            let _e954 = frame;
                            local_38 = _e954.ground_color.xyz;
                        } else {
                            local_38 = kGroundColour;
                        }
                        let _e958 = local_38;
                        cov_gnd_col = _e958;
                        let _e960 = frame;
                        if (_e960.sun_color.w >= 0f) {
                            let _e965 = frame;
                            local_39 = clamp(_e965.sun_color.w, 0f, 1f);
                        } else {
                            let _e971 = frame;
                            local_39 = clamp(_e971.shadow.z, 0f, 1f);
                        }
                        let _e978 = local_39;
                        cov_sh_scale = _e978;
                        let _e980 = cov_n;
                        let _e981 = cov_sun;
                        cov_ndl = max(dot(_e980, _e981), 0f);
                        let _e988 = cov_sh_scale;
                        let _e991 = cov_ndl;
                        let _e997 = cov_eye_dist;
                        if (((_e988 > 0.001f) && (_e991 > 0f)) && ((!(kMobileFast) || kThreeCascades) || (_e997 < 420f))) {
                            {
                                let _e1002 = v_position_1;
                                let _e1003 = cov_n;
                                let _e1006 = sun_shadow(_e1002, _e1003, false, true);
                                cov_raw_sh = _e1006;
                            }
                        }
                        let _e1008 = cov_raw_sh;
                        let _e1009 = cov_sh_scale;
                        cov_shade = mix(1f, _e1008, _e1009);
                        let _e1012 = flags;
                        cov_is_prop = ((_e1012 & 896u) != 0u);
                        let _e1025 = cov_up;
                        let _e1026 = cov_sun;
                        let _e1030 = frame;
                        cov_day_bounce = (smoothstep(-0.02f, 0.18f, dot(_e1025, _e1026)) * (1f - clamp(_e1030.sky_color.w, 0f, 1f)));
                        let _e1039 = cov_is_prop;
                        if _e1039 {
                            let _e1041 = cov_sky_col;
                            let _e1044 = cov_gnd_col;
                            local_40 = ((0.7f * _e1041) + (0.3f * _e1044));
                        } else {
                            let _e1047 = cov_gnd_col;
                            let _e1048 = cov_sky_col;
                            let _e1051 = cov_n;
                            let _e1052 = cov_up;
                            local_40 = mix(_e1047, _e1048, vec3((0.5f + (0.5f * dot(_e1051, _e1052)))));
                        }
                        let _e1059 = local_40;
                        let _e1062 = cov_day_bounce;
                        cov_hemi = (_e1059 * mix(1f, 1.24f, _e1062));
                        let _e1066 = cov_t;
                        let _e1068 = cov_sun_col;
                        let _e1071 = cov_day_bounce;
                        let _e1074 = cov_ndl;
                        let _e1076 = cov_shade;
                        let _e1078 = cov_hemi;
                        let _e1080 = cov_ao;
                        let _e1083 = draw;
                        cov_col = ((_e1066.xyz * (((((_e1068 * mix(1f, 1.36f, _e1071)) * _e1074) * _e1076) + _e1078) * _e1080)) * _e1083.up.w);
                        let _e1088 = flags;
                        if ((_e1088 & 393216u) == 393216u) {
                            {
                                let _e1099 = cov_up;
                                let _e1100 = cov_sun;
                                cov_sss_vis = smoothstep(0.02f, 0.22f, clamp(dot(_e1099, _e1100), 0f, 1f));
                                let _e1107 = cov_sss_vis;
                                if (_e1107 > 0.001f) {
                                    {
                                        let _e1110 = cov_view;
                                        let _e1111 = cov_sun;
                                        cbsd = clamp(dot(_e1110, -(_e1111)), 0f, 1f);
                                        let _e1118 = cbsd;
                                        cbs = pow(_e1118, 1.8f);
                                        let _e1122 = cov_n;
                                        let _e1124 = cov_sun;
                                        crw = clamp(((dot(-(_e1122), _e1124) * 0.5f) + 0.5f), 0f, 1f);
                                        let _e1134 = cov_col;
                                        let _e1135 = cov_t;
                                        let _e1142 = cov_sun_col;
                                        let _e1144 = cbs;
                                        let _e1147 = crw;
                                        let _e1154 = cov_shade;
                                        let _e1158 = cov_sss_vis;
                                        let _e1161 = cov_ao;
                                        let _e1163 = draw;
                                        cov_col = (_e1134 + (((((((_e1135.xyz * vec3<f32>(1.26f, 1.08f, 0.74f)) * _e1142) * ((_e1144 * 0.62f) + (_e1147 * 0.38f))) * mix(0.5f, 1f, _e1154)) * (0.72f * _e1158)) * _e1161) * _e1163.up.w));
                                    }
                                }
                            }
                        }
                        let _e1171 = cov_eye_dist;
                        if ((!(kEnvProbe) && !(kWorldDayOnly)) && (_e1171 < 42f)) {
                            {
                                let _e1175 = headlights;
                                chl_count = min(i32((_e1175.count_night.x + 0.5f)), 2i);
                                let _e1184 = headlights;
                                chl_night = _e1184.count_night.y;
                                let _e1188 = chl_count;
                                let _e1191 = chl_night;
                                if ((_e1188 > 0i) && (_e1191 > 0.02f)) {
                                    {
                                        loop {
                                            let _e1200 = i_4;
                                            let _e1201 = chl_count;
                                            if !((_e1200 < _e1201)) {
                                                break;
                                            }
                                            {
                                                let _e1207 = i_4;
                                                let _e1210 = headlights.beams[_e1207];
                                                origin = _e1210.origin_range.xyz;
                                                let _e1214 = i_4;
                                                let _e1217 = headlights.beams[_e1214];
                                                range = _e1217.origin_range.w;
                                                let _e1221 = v_position_1;
                                                let _e1222 = origin;
                                                to_p = (_e1221 - _e1222);
                                                let _e1225 = to_p;
                                                let _e1226 = to_p;
                                                d2_ = dot(_e1225, _e1226);
                                                let _e1229 = d2_;
                                                let _e1230 = range;
                                                let _e1231 = range;
                                                let _e1234 = d2_;
                                                if ((_e1229 >= (_e1230 * _e1231)) || (_e1234 < 0.04f)) {
                                                    continue;
                                                }
                                                let _e1238 = to_p;
                                                let _e1239 = i_4;
                                                let _e1242 = headlights.beams[_e1239];
                                                if (dot(_e1238, _e1242.dir_power.xyz) <= 0.15f) {
                                                    continue;
                                                }
                                                let _e1248 = i_4;
                                                let _e1251 = headlights.beams[_e1248];
                                                let _e1253 = v_position_1;
                                                c_11 = (_e1251.proj * vec4<f32>(_e1253.x, _e1253.y, _e1253.z, 1f));
                                                let _e1261 = c_11;
                                                if (_e1261.w <= 0.05f) {
                                                    continue;
                                                }
                                                let _e1265 = c_11;
                                                let _e1267 = c_11;
                                                buv = (((_e1265.xy / vec2(_e1267.w)) * 0.5f) + vec2(0.5f));
                                                let _e1277 = buv;
                                                let _e1281 = buv;
                                                let _e1286 = buv;
                                                let _e1291 = buv;
                                                if ((((_e1277.x <= 0f) || (_e1281.x >= 1f)) || (_e1286.y <= 0f)) || (_e1291.y >= 1f)) {
                                                    continue;
                                                }
                                                let _e1296 = buv;
                                                let _e1297 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e1296);
                                                ck = _e1297;
                                                let _e1299 = ck;
                                                let _e1301 = ck;
                                                let _e1304 = ck;
                                                let _e1307 = ck;
                                                pat = (max(max(_e1299.x, _e1301.y), _e1304.z) * max(_e1307.w, 0.25f));
                                                let _e1313 = d2_;
                                                dist = sqrt(_e1313);
                                                let _e1317 = dist;
                                                let _e1318 = range;
                                                att = pow(clamp((1f - (_e1317 / _e1318)), 0f, 1f), 1.65f);
                                                let _e1329 = buv;
                                                let _e1336 = buv;
                                                let _e1344 = buv;
                                                let _e1352 = buv;
                                                edge = (((smoothstep(0f, 0.22f, f32(_e1329.x)) * (1f - smoothstep(0.78f, 1f, f32(_e1336.x)))) * smoothstep(0f, 0.16f, f32(_e1344.y))) * (1f - smoothstep(0.84f, 1f, f32(_e1352.y))));
                                                let _e1359 = cov_n;
                                                let _e1360 = to_p;
                                                let _e1362 = dist;
                                                nl_hl = dot(_e1359, vec3<f32>((-(_e1360) / vec3(_e1362))));
                                                let _e1371 = nl_hl;
                                                let _e1375 = nl_hl;
                                                facing = (smoothstep(-0.05f, 0.04f, _e1371) * mix(0.28f, 1f, clamp(_e1375, 0f, 1f)));
                                                let _e1382 = chl_sum;
                                                let _e1383 = i_4;
                                                let _e1386 = headlights.beams[_e1383];
                                                let _e1394 = pat;
                                                let _e1396 = att;
                                                let _e1398 = edge;
                                                let _e1400 = facing;
                                                let _e1402 = i_4;
                                                let _e1405 = headlights.beams[_e1402];
                                                chl_sum = (_e1382 + ((((((_e1386.color.xyz * vec3<f32>(1f, 0.97f, 0.9f)) * _e1394) * _e1396) * _e1398) * _e1400) * _e1405.dir_power.w));
                                            }
                                            continuing {
                                                let _e1204 = i_4;
                                                i_4 = (_e1204 + 1i);
                                            }
                                        }
                                        let _e1410 = chl_sum;
                                        let _e1413 = chl_sum;
                                        chl_sum = (_e1410 / (vec3(1f) + (_e1413 * 0.22f)));
                                        let _e1418 = cov_col;
                                        let _e1419 = cov_t;
                                        let _e1421 = chl_sum;
                                        let _e1423 = chl_night;
                                        let _e1425 = draw;
                                        cov_col = (_e1418 + (((_e1419.xyz * _e1421) * _e1423) * _e1425.up.w));
                                    }
                                }
                            }
                        }
                        let _e1430 = flags;
                        if ((_e1430 & kFlagEmissiveMap) != 0u) {
                            {
                                let _e1434 = draw;
                                let _e1437 = draw;
                                em_f = clamp(((_e1434.params.z - floor((_e1437.params.z + 0.01f))) / 0.45f), 0f, 1f);
                                let _e1450 = v_emissive_thresh_1;
                                let _e1453 = v_emissive_thresh_1;
                                let _e1456 = frame;
                                let _e1460 = em_f;
                                em_g = max(smoothstep((_e1450 - 0.04f), (_e1453 + 0.04f), _e1456.sky_color.w), _e1460);
                                let _e1463 = em_g;
                                if (_e1463 > 0.002f) {
                                    {
                                        let _e1466 = v_uv0_1;
                                        let _e1467 = draw;
                                        em_uv = (_e1466 * _e1467.tint.xy);
                                        let _e1472 = flags;
                                        if ((_e1472 & kFlagLightMap) != 0u) {
                                            let _e1476 = em_uv;
                                            let _e1477 = textureSample(layer_c_tex, layer_c_smp, _e1476);
                                            local_41 = _e1477.xyz;
                                        } else {
                                            let _e1479 = em_uv;
                                            let _e1480 = textureSample(light_map_tex, light_map_smp, _e1479);
                                            local_41 = _e1480.xyz;
                                        }
                                        let _e1483 = local_41;
                                        em = _e1483;
                                        let _e1485 = cov_col;
                                        let _e1486 = em;
                                        let _e1487 = em_g;
                                        let _e1491 = draw;
                                        cov_col = (_e1485 + (((_e1486 * _e1487) * 1.6f) * _e1491.up.w));
                                    }
                                }
                            }
                        }
                        let _e1496 = cov_col;
                        let _e1497 = cov_eye_dist;
                        let _e1498 = cov_view;
                        let _e1500 = cov_up;
                        let _e1501 = cov_sun;
                        let _e1502 = apply_haze_dir(_e1496, _e1497, -(_e1498), _e1500, _e1501);
                        cov_col = _e1502;
                        let _e1503 = cov_col;
                        let _e1504 = out_rgb(_e1503);
                        let _e1505 = early_a2c_alpha;
                        out_color = vec4<f32>(_e1504.x, _e1504.y, _e1504.z, _e1505);
                        return;
                    }
                } else {
                    {
                        let _e1512 = flags;
                        if ((kWorldPassMode != 2i) && ((_e1512 & kFlagUnlitVertexColor) != 0u)) {
                            {
                                let _e1517 = flags;
                                if ((_e1517 & kFlagTextured) != 0u) {
                                    {
                                        let _e1521 = draw;
                                        up_led = normalize(_e1521.up.xyz);
                                        let _e1526 = draw;
                                        sun_led = normalize(_e1526.sun.xyz);
                                        let _e1531 = frame;
                                        t_led = max(_e1531.env_basis_x.w, 0f);
                                        let _e1537 = draw;
                                        mask_rep = clamp(_e1537.tint.z, 4f, 128f);
                                        let _e1544 = v_uv0_1;
                                        anim_uv = _e1544;
                                        let _e1548 = draw;
                                        if (_e1548.tint.w < 1.5f) {
                                            {
                                                let _e1557 = t_led;
                                                if (_e1557 < 1.5f) {
                                                    {
                                                        row_idx = 0i;
                                                        let _e1563 = t_led;
                                                        beat = (1f + (0.3f * exp((-(fract((_e1563 / 1.5f))) * 4f))));
                                                    }
                                                } else {
                                                    let _e1573 = t_led;
                                                    if (_e1573 < 3f) {
                                                        {
                                                            row_idx = 1i;
                                                            let _e1579 = t_led;
                                                            beat = (1f + (0.3f * exp((-(fract(((_e1579 - 1.5f) / 1.5f))) * 4f))));
                                                        }
                                                    } else {
                                                        let _e1591 = t_led;
                                                        if (_e1591 < 4f) {
                                                            {
                                                                row_idx = 2i;
                                                                let _e1597 = t_led;
                                                                beat = (1.05f + (0.38f * exp((-(fract(_e1597)) * 4.5f))));
                                                            }
                                                        } else {
                                                            let _e1605 = t_led;
                                                            if (_e1605 < 5f) {
                                                                {
                                                                    row_idx = 3i;
                                                                    let _e1611 = t_led;
                                                                    beat = (1.1f + (0.42f * exp((-(fract(_e1611)) * 4.5f))));
                                                                }
                                                            } else {
                                                                let _e1619 = t_led;
                                                                if (_e1619 < 6f) {
                                                                    {
                                                                        row_idx = 4i;
                                                                        let _e1625 = t_led;
                                                                        beat = (1.15f + (0.48f * exp((-(fract(_e1625)) * 4.5f))));
                                                                    }
                                                                } else {
                                                                    let _e1633 = t_led;
                                                                    if (_e1633 < 10.5f) {
                                                                        {
                                                                            let _e1637 = t_led;
                                                                            row_idx = (5i + i32(floor((fract((_e1637 * 2.5f)) * 2f))));
                                                                            let _e1648 = t_led;
                                                                            beat = (1.25f + (0.3f * sin((_e1648 * 15.707963f))));
                                                                        }
                                                                    } else {
                                                                        {
                                                                            row_idx = 7i;
                                                                            let _e1657 = t_led;
                                                                            beat = (0.95f + (0.08f * sin((_e1657 * 2.2f))));
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e1663 = v_uv0_1;
                                                let _e1665 = v_uv0_1;
                                                let _e1667 = row_idx;
                                                anim_uv = vec2<f32>(_e1663.x, fract((_e1665.y + (f32(_e1667) * 0.125f))));
                                                let _e1675 = beat;
                                                emissive_boost = (1.55f * _e1675);
                                            }
                                        } else {
                                            {
                                                let _e1677 = t_led;
                                                let _e1680 = floor((_e1677 * 0.75f));
                                                frame_idx = i32((_e1680 - (floor((_e1680 / 16f)) * 16f)));
                                                let _e1688 = frame_idx;
                                                col_i = (_e1688 % 8i);
                                                let _e1692 = frame_idx;
                                                row_i = (_e1692 / 8i);
                                                let _e1696 = v_uv0_1;
                                                let _e1698 = col_i;
                                                let _e1704 = v_uv0_1;
                                                let _e1706 = row_i;
                                                anim_uv = vec2<f32>(fract((_e1696.x + (f32(_e1698) * 0.125f))), fract((_e1704.y + (f32(_e1706) * 0.5f))));
                                                emissive_boost = 1.3f;
                                            }
                                        }
                                        let _e1714 = anim_uv;
                                        let _e1715 = textureSample(albedo_tex, albedo_smp, _e1714);
                                        led_rgb = _e1715.xyz;
                                        let _e1718 = flags;
                                        if ((_e1718 & kFlagVertexBlend) != 0u) {
                                            {
                                                let _e1722 = v_uv0_1;
                                                let _e1723 = mask_rep;
                                                let _e1725 = textureSample(layer_b_tex, layer_b_smp, (_e1722 * _e1723));
                                                mask_rgb = _e1725.xyz;
                                                let _e1728 = mask_rgb;
                                                mask_luma = clamp(dot(_e1728, vec3(0.3333f)), 0f, 1f);
                                                let _e1736 = led_rgb;
                                                let _e1739 = mask_luma;
                                                led_rgb = (_e1736 * mix(0.62f, 1.18f, _e1739));
                                            }
                                        }
                                        let _e1742 = led_rgb;
                                        let _e1743 = emissive_boost;
                                        let _e1745 = draw;
                                        led_col = ((_e1742 * _e1743) * _e1745.up.w);
                                        let _e1750 = led_col;
                                        let _e1751 = v_position_1;
                                        let _e1752 = up_led;
                                        let _e1753 = sun_led;
                                        let _e1754 = apply_haze(_e1750, _e1751, _e1752, _e1753);
                                        led_col = _e1754;
                                        let _e1755 = led_col;
                                        let _e1756 = out_rgb(_e1755);
                                        if kLinearOut {
                                            local_42 = 0f;
                                        } else {
                                            local_42 = 1f;
                                        }
                                        let _e1760 = local_42;
                                        out_color = vec4<f32>(_e1756.x, _e1756.y, _e1756.z, _e1760);
                                        return;
                                    }
                                } else {
                                    let _e1765 = draw;
                                    if (_e1765.params.w > 1.5f) {
                                        {
                                            let _e1770 = v_colour_1;
                                            t_lo = clamp(((_e1770.x - 0.17255f) / 0.58039f), 0f, 1f);
                                            let _e1784 = t_lo;
                                            g_expected = (0.57647f + (0.06667f * _e1784));
                                            let _e1788 = g_expected;
                                            let _e1789 = v_colour_1;
                                            t_hi = clamp(((_e1788 - _e1789.y) / 0.4902f), 0f, 1f);
                                            let _e1801 = t_lo;
                                            let _e1802 = t_hi;
                                            u_heat = (0.5f * (_e1801 + _e1802));
                                            let _e1826 = srgb_green;
                                            let _e1827 = srgb_yellow;
                                            let _e1830 = u_heat;
                                            srgb_col = mix(_e1826, _e1827, vec3(smoothstep(0f, 0.48f, _e1830)));
                                            let _e1835 = srgb_col;
                                            let _e1836 = srgb_orange;
                                            let _e1839 = u_heat;
                                            srgb_col = mix(_e1835, _e1836, vec3(smoothstep(0.46f, 0.76f, _e1839)));
                                            let _e1843 = srgb_col;
                                            let _e1844 = srgb_red;
                                            let _e1847 = u_heat;
                                            srgb_col = mix(_e1843, _e1844, vec3(smoothstep(0.72f, 1f, _e1847)));
                                            let _e1855 = v_uv0_1;
                                            au = abs(_e1855.x);
                                            let _e1859 = v_uv0_1;
                                            let _e1861 = au;
                                            let _e1862 = kChevronSweep;
                                            chev_s = (_e1859.y + (_e1861 * _e1862));
                                            let _e1866 = chev_s;
                                            let _e1867 = kChevronPitch;
                                            cell_u = (_e1866 / _e1867);
                                            let _e1870 = cell_u;
                                            phase = f32(fract(_e1870));
                                            let _e1874 = cell_u;
                                            let _e1875 = fwidth(_e1874);
                                            aa_s = max(_e1875, 0.012f);
                                            let _e1879 = v_uv0_1;
                                            let _e1881 = fwidth(_e1879.x);
                                            aa_u = f32(max(_e1881, 0.014f));
                                            let _e1888 = aa_u;
                                            let _e1891 = aa_u;
                                            let _e1893 = au;
                                            lat_ribbon = (1f - smoothstep((0.6f - _e1888), (0.96f + _e1891), _e1893));
                                            let _e1900 = au;
                                            spine_soft = (1f - smoothstep(0f, 0.72f, _e1900));
                                            let _e1905 = aa_u;
                                            let _e1908 = au;
                                            let _e1913 = aa_u;
                                            let _e1915 = au;
                                            edge_frame = (smoothstep((0.76f - _e1905), 0.88f, _e1908) * (1f - smoothstep(0.9f, (0.98f + _e1913), _e1915)));
                                            let _e1920 = au;
                                            wing_taper = (_e1920 * 0.055f);
                                            let _e1925 = wing_taper;
                                            let _e1927 = aa_s;
                                            let _e1932 = wing_taper;
                                            let _e1934 = aa_s;
                                            let _e1938 = phase;
                                            back_edge = smoothstep(((0.46f + _e1925) - (_e1927 * 0.85f)), ((0.51f + _e1932) + (_e1934 * 0.85f)), _e1938);
                                            let _e1943 = aa_s;
                                            let _e1948 = aa_s;
                                            let _e1952 = phase;
                                            front_edge = (1f - smoothstep((0.84f - (_e1943 * 0.85f)), (0.89f + (_e1948 * 0.85f)), _e1952));
                                            let _e1956 = back_edge;
                                            let _e1957 = front_edge;
                                            chev_raw = (_e1956 * _e1957);
                                            let _e1962 = aa_s;
                                            far_filter = smoothstep(0.18f, 0.48f, _e1962);
                                            let _e1965 = chev_raw;
                                            let _e1967 = far_filter;
                                            chev_mask = mix(_e1965, 0.38f, _e1967);
                                            let _e1972 = aa_u;
                                            let _e1975 = aa_u;
                                            let _e1977 = au;
                                            chev_lat = (1f - smoothstep((0.74f - _e1972), (0.94f + _e1975), _e1977));
                                            let _e1981 = chev_mask;
                                            let _e1982 = chev_lat;
                                            chev = (_e1981 * _e1982);
                                            let _e1987 = phase;
                                            let _e1989 = front_edge;
                                            let _e1992 = far_filter;
                                            let _e1995 = chev_lat;
                                            lead_rim = (((smoothstep(0.68f, 0.85f, _e1987) * _e1989) * (1f - _e1992)) * _e1995);
                                            let _e1998 = lead_rim;
                                            let _e2001 = chev;
                                            let _e2005 = spine_soft;
                                            highlight = clamp((((_e1998 * 0.42f) + (_e2001 * 0.18f)) + (_e2005 * 0.1f)), 0f, 0.55f);
                                            let _e2013 = srgb_col;
                                            let _e2014 = srgb_col;
                                            let _e2023 = highlight;
                                            srgb_lit = mix(_e2013, min((_e2014 + vec3<f32>(0.18f, 0.18f, 0.16f)), vec3(1f)), vec3(_e2023));
                                            let _e2027 = srgb_lit;
                                            let _e2030 = edge_frame;
                                            srgb_lit = (_e2027 * (1f - (0.35f * _e2030)));
                                            let _e2034 = srgb_lit;
                                            lin_col = pow(max(_e2034, vec3(0f)), vec3(2.2f));
                                            let _e2042 = frame;
                                            night_k = clamp(_e2042.sky_color.w, 0f, 1f);
                                            let _e2051 = night_k;
                                            tod_gain = mix(2.15f, 0.92f, _e2051);
                                            let _e2058 = u_heat;
                                            brake_presence = mix(1f, 1.18f, smoothstep(0.45f, 0.9f, _e2058));
                                            let _e2062 = lat_ribbon;
                                            let _e2065 = spine_soft;
                                            let _e2069 = edge_frame;
                                            ribbon_a = ((_e2062 * (0.34f + (0.12f * _e2065))) + (_e2069 * 0.22f));
                                            let _e2074 = chev;
                                            chev_a = (_e2074 * 0.56f);
                                            let _e2078 = ribbon_a;
                                            let _e2079 = chev_a;
                                            let _e2081 = brake_presence;
                                            shape_a = clamp(((_e2078 + _e2079) * _e2081), 0f, 0.9f);
                                            let _e2087 = shape_a;
                                            let _e2088 = v_colour_1;
                                            a_3 = (_e2087 * _e2088.w);
                                            let _e2092 = a_3;
                                            if (_e2092 > 0.004f) {
                                                let _e2095 = lin_col;
                                                let _e2096 = draw;
                                                let _e2100 = tod_gain;
                                                let _e2102 = out_rgb(((_e2095 * _e2096.up.w) * _e2100));
                                                local_43 = _e2102;
                                            } else {
                                                local_43 = vec3(0f);
                                            }
                                            let _e2106 = local_43;
                                            encoded = _e2106;
                                            let _e2108 = encoded;
                                            let _e2109 = a_3;
                                            let _e2110 = (_e2108 * _e2109);
                                            let _e2111 = a_3;
                                            out_color = vec4<f32>(_e2110.x, _e2110.y, _e2110.z, _e2111);
                                            return;
                                        }
                                    } else {
                                        {
                                            let _e2116 = v_colour_1;
                                            c_12 = pow(_e2116.xyz, vec3(2.2f));
                                            let _e2122 = c_12;
                                            let _e2123 = draw;
                                            let _e2127 = out_rgb((_e2122 * _e2123.up.w));
                                            encoded_1 = _e2127;
                                            let _e2129 = v_colour_1;
                                            a_4 = _e2129.w;
                                            let _e2132 = encoded_1;
                                            let _e2133 = a_4;
                                            let _e2134 = (_e2132 * _e2133);
                                            let _e2135 = a_4;
                                            out_color = vec4<f32>(_e2134.x, _e2134.y, _e2134.z, _e2135);
                                            return;
                                        }
                                    }
                                }
                            }
                        } else {
                            {
                                let _e2140 = draw;
                                up_10 = normalize(_e2140.up.xyz);
                                let _e2145 = draw;
                                sun_8 = normalize(_e2145.sun.xyz);
                                let _e2150 = frame;
                                let _e2153 = v_position_1;
                                to_eye = (_e2150.eye.xyz - _e2153);
                                let _e2156 = to_eye;
                                eye_dist = length(_e2156);
                                let _e2159 = to_eye;
                                let _e2160 = eye_dist;
                                view = vec3<f32>((_e2159 / vec3(max(_e2160, 0.0001f))));
                                let _e2168 = v_normal_1;
                                let _e2169 = v_normal_1;
                                if (dot(_e2168, _e2169) > 0.00000001f) {
                                    {
                                        let _e2173 = v_normal_1;
                                        n_geom = normalize(_e2173);
                                    }
                                } else {
                                    {
                                        let _e2175 = dp1_quad;
                                        let _e2176 = dp2_quad;
                                        fn_ = cross(_e2175, _e2176);
                                        let _e2179 = fn_;
                                        let _e2180 = fn_;
                                        if (dot(_e2179, _e2180) > 0.0000000001f) {
                                            let _e2184 = fn_;
                                            local_44 = vec3<f32>(normalize(_e2184));
                                        } else {
                                            let _e2187 = up_10;
                                            local_44 = _e2187;
                                        }
                                        let _e2189 = local_44;
                                        n_geom = _e2189;
                                    }
                                }
                                let _e2190 = blend_2;
                                let _e2192 = flags;
                                let _e2197 = flags;
                                let _e2202 = n_geom;
                                let _e2203 = view;
                                if ((((_e2190 == kCoverage) || ((_e2192 & kFlagAnimFlag) != 0u)) && ((_e2197 & kFlagBillboard) == 0u)) && (dot(_e2202, _e2203) < 0f)) {
                                    {
                                        let _e2208 = n_geom;
                                        n_geom = -(_e2208);
                                    }
                                }
                                let _e2210 = frame;
                                if (_e2210.sun_color.w >= 0f) {
                                    let _e2215 = frame;
                                    local_45 = _e2215.sun_color.xyz;
                                } else {
                                    local_45 = kSunColour;
                                }
                                let _e2219 = local_45;
                                sun_col = _e2219;
                                let _e2221 = frame;
                                if (_e2221.sun_color.w >= 0f) {
                                    let _e2226 = frame;
                                    local_46 = _e2226.sky_color.xyz;
                                } else {
                                    local_46 = kSkyColour;
                                }
                                let _e2230 = local_46;
                                sky_col = _e2230;
                                let _e2232 = frame;
                                if (_e2232.sun_color.w >= 0f) {
                                    let _e2237 = frame;
                                    local_47 = _e2237.ground_color.xyz;
                                } else {
                                    local_47 = kGroundColour;
                                }
                                let _e2241 = local_47;
                                gnd_col = _e2241;
                                let _e2243 = frame;
                                if (_e2243.sun_color.w >= 0f) {
                                    let _e2248 = frame;
                                    local_48 = clamp(_e2248.sun_color.w, 0f, 1f);
                                } else {
                                    let _e2254 = frame;
                                    local_48 = clamp(_e2254.shadow.z, 0f, 1f);
                                }
                                let _e2261 = local_48;
                                shadow_scale = _e2261;
                                let _e2265 = flags;
                                if ((kWorldPassMode == 3i) && ((_e2265 & kFlagWater) != 0u)) {
                                    {
                                        let _e2270 = frame;
                                        t_sec = _e2270.env_basis_x.w;
                                        let _e2274 = v_uv2_1;
                                        wp = _e2274;
                                        let _e2276 = frame;
                                        t_x = normalize(_e2276.env_basis_x.xyz);
                                        let _e2281 = frame;
                                        t_z = normalize(_e2281.env_basis_z.xyz);
                                        let _e2286 = t_x;
                                        let _e2287 = n_geom;
                                        let _e2288 = t_x;
                                        let _e2289 = n_geom;
                                        t_proj = (_e2286 - (_e2287 * dot(_e2288, _e2289)));
                                        let _e2294 = t_proj;
                                        let _e2295 = t_proj;
                                        if (dot(_e2294, _e2295) > 0.0001f) {
                                            let _e2299 = t_proj;
                                            local_49 = normalize(_e2299);
                                        } else {
                                            let _e2301 = t_z;
                                            local_49 = _e2301;
                                        }
                                        let _e2303 = local_49;
                                        t_hat = _e2303;
                                        let _e2305 = n_geom;
                                        let _e2306 = t_hat;
                                        b_hat = normalize(cross(_e2305, _e2306));
                                        let _e2310 = uv0_dx_quad;
                                        let _e2312 = uv0_dy_quad;
                                        has_authored_flow_uv = ((length(_e2310) + length(_e2312)) > 0.00001f);
                                        let _e2318 = n_geom;
                                        nw = _e2318;
                                        let _e2320 = flags;
                                        if ((_e2320 & kFlagNormalMap) != 0u) {
                                            {
                                                let _e2326 = has_authored_flow_uv;
                                                if _e2326 {
                                                    {
                                                        let _e2327 = v_uv0_1;
                                                        let _e2330 = t_sec;
                                                        wuv_a = ((_e2327 * 50f) + (_e2330 * vec2<f32>(0.1f, 0.01f)));
                                                        let _e2336 = v_uv0_1;
                                                        let _e2339 = t_sec;
                                                        wuv_b = ((_e2336 * 30f) + (_e2339 * vec2<f32>(0.1f, 0.015f)));
                                                    }
                                                } else {
                                                    {
                                                        let _e2345 = wp;
                                                        let _e2348 = t_sec;
                                                        wuv_a = ((_e2345 * 0.145f) + (_e2348 * vec2<f32>(0.1f, 0.01f)));
                                                        let _e2354 = wp;
                                                        let _e2357 = t_sec;
                                                        wuv_b = ((_e2354 * 0.09f) + (_e2357 * vec2<f32>(0.1f, 0.015f)));
                                                    }
                                                }
                                                let _e2363 = wuv_a;
                                                let _e2364 = textureSample(normal_map_tex, normal_map_smp, _e2363);
                                                na = _e2364.xy;
                                                let _e2367 = flags;
                                                if ((_e2367 & kFlagWaterNormalB) != 0u) {
                                                    let _e2371 = wuv_b;
                                                    let _e2372 = textureSample(layer_b_tex, layer_b_smp, _e2371);
                                                    local_50 = _e2372.xy;
                                                } else {
                                                    let _e2374 = wuv_b;
                                                    let _e2375 = textureSample(normal_map_tex, normal_map_smp, _e2374);
                                                    local_50 = _e2375.xy;
                                                }
                                                let _e2378 = local_50;
                                                nb = _e2378;
                                                let _e2380 = nb;
                                                let _e2381 = na;
                                                let _e2382 = water_overlay(_e2380, _e2381);
                                                nm = _e2382;
                                                let _e2385 = nm;
                                                t_xy = ((2f * _e2385) - vec2(1f));
                                                let _e2392 = t_xy;
                                                let _e2393 = t_xy;
                                                t_zn = sqrt(max((1f - dot(_e2392, _e2393)), 0f));
                                                let _e2400 = t_hat;
                                                let _e2402 = t_xy;
                                                let _e2405 = b_hat;
                                                let _e2406 = t_xy;
                                                let _e2410 = n_geom;
                                                let _e2411 = t_zn;
                                                n_ts = normalize((((-(_e2400) * _e2402.x) + (_e2405 * _e2406.y)) + (_e2410 * _e2411)));
                                                let _e2416 = n_geom;
                                                let _e2417 = n_ts;
                                                nw = normalize(mix(_e2416, _e2417, vec3(0.1f)));
                                            }
                                        } else {
                                            {
                                                let _e2422 = wp;
                                                let _e2427 = t_sec;
                                                s0_ = (dot(_e2422, vec2<f32>(0.82f, 0.28f)) - (_e2427 * 1.25f));
                                                let _e2432 = wp;
                                                let _e2438 = t_sec;
                                                s1_ = (dot(_e2432, vec2<f32>(-0.44f, 1.18f)) - (_e2438 * 1.65f));
                                                let _e2444 = s0_;
                                                let _e2450 = s1_;
                                                let _e2457 = s0_;
                                                let _e2463 = s1_;
                                                grad = vec2<f32>((((0.82f * cos(_e2444)) * 0.08f) - ((0.44f * cos(_e2450)) * 0.06f)), (((0.28f * cos(_e2457)) * 0.08f) + ((1.18f * cos(_e2463)) * 0.06f)));
                                                let _e2471 = n_geom;
                                                let _e2472 = t_hat;
                                                let _e2473 = grad;
                                                let _e2476 = b_hat;
                                                let _e2477 = grad;
                                                nw = normalize((_e2471 + ((_e2472 * _e2473.x) + (_e2476 * _e2477.y))));
                                            }
                                        }
                                        let _e2485 = view;
                                        let _e2486 = nw;
                                        fresnel = clamp((0.6f * (1f - abs(dot(_e2485, _e2486)))), 0f, 1f);
                                        let _e2495 = view;
                                        let _e2497 = nw;
                                        r_dir = reflect(-(_e2495), _e2497);
                                        let _e2500 = r_dir;
                                        let _e2501 = up_10;
                                        r_up = dot(_e2500, _e2501);
                                        let _e2504 = r_up;
                                        if (_e2504 < 0.02f) {
                                            {
                                                let _e2507 = r_dir;
                                                let _e2508 = up_10;
                                                let _e2510 = r_up;
                                                r_dir = normalize((_e2507 + (_e2508 * (0.02f - _e2510))));
                                            }
                                        }
                                        let _e2515 = frame;
                                        if (_e2515.shadow_far_bias.z > 0.5f) {
                                            let _e2520 = r_dir;
                                            let _e2521 = render_to_game_dir(_e2520);
                                            let _e2523 = textureSampleLevel(environment_tex, environment_smp, _e2521, 0.25f);
                                            let _e2526 = sanitize_hdr(_e2523.xyz, 32f);
                                            local_51 = _e2526;
                                        } else {
                                            let _e2527 = r_dir;
                                            let _e2528 = up_10;
                                            let _e2529 = sun_8;
                                            let _e2530 = sky_colour(_e2527, _e2528, _e2529);
                                            let _e2532 = sanitize_hdr(_e2530, 32f);
                                            local_51 = _e2532;
                                        }
                                        let _e2534 = local_51;
                                        refl = _e2534;
                                        let _e2537 = sky_col;
                                        let _e2540 = gnd_col;
                                        amb_w = ((0.7f * _e2537) + (0.3f * _e2540));
                                        let _e2544 = amb_w;
                                        let _e2545 = sun_col;
                                        e_lit = clamp((_e2544 + _e2545), vec3(0f), vec3(1f));
                                        let _e2561 = fresnel;
                                        c_body = mix(vec3<f32>(0.00121f, 0.00121f, 0.00182f), vec3<f32>(0.04971f, 0.05448f, 0.0648f), vec3(_e2561));
                                        let _e2565 = e_lit;
                                        let _e2566 = c_body;
                                        let _e2567 = refl;
                                        let _e2568 = fresnel;
                                        c_base = (_e2565 * (_e2566 + ((_e2567 * _e2568) * 0.9f)));
                                        let _e2578 = up_10;
                                        let _e2579 = sun_8;
                                        sun_above = smoothstep(-0.04f, 0.14f, dot(_e2578, _e2579));
                                        let _e2583 = view;
                                        let _e2584 = sun_8;
                                        let _e2585 = safe_half_vec(_e2583, _e2584);
                                        h_w = _e2585;
                                        let _e2587 = nw;
                                        let _e2588 = h_w;
                                        nh_3 = clamp(dot(_e2587, _e2588), 0f, 1f);
                                        let _e2594 = shadow_scale;
                                        if (_e2594 > 0.001f) {
                                            let _e2598 = v_position_1;
                                            let _e2599 = n_geom;
                                            let _e2600 = sun_shadow_pcf(_e2598, _e2599);
                                            let _e2601 = shadow_scale;
                                            local_52 = mix(1f, _e2600, _e2601);
                                        } else {
                                            local_52 = 1f;
                                        }
                                        let _e2605 = local_52;
                                        shade_w = _e2605;
                                        let _e2607 = sun_col;
                                        let _e2608 = nh_3;
                                        let _e2610 = safe_spec_pow_hp(_e2608, 1300f);
                                        let _e2614 = fresnel;
                                        let _e2619 = shade_w;
                                        let _e2621 = sun_above;
                                        spec_col = ((((_e2607 * f32(_e2610)) * ((0.2f * _e2614) * 8f)) * _e2619) * _e2621);
                                        let _e2624 = c_base;
                                        let _e2625 = spec_col;
                                        w_col = (_e2624 + _e2625);
                                        if kMobileFast {
                                            local_53 = 4i;
                                        } else {
                                            local_53 = 24i;
                                        }
                                        let _e2631 = local_53;
                                        hl_cap_w = _e2631;
                                        let _e2633 = headlights;
                                        let _e2639 = hl_cap_w;
                                        hl_count_w = min(i32((_e2633.count_night.x + 0.5f)), _e2639);
                                        let _e2642 = headlights;
                                        hl_night_w = _e2642.count_night.y;
                                        let _e2647 = hl_count_w;
                                        let _e2651 = hl_night_w;
                                        if kMobileFast {
                                            local_54 = 0.02f;
                                        } else {
                                            local_54 = 0.004f;
                                        }
                                        let _e2655 = local_54;
                                        let _e2659 = eye_dist;
                                        if (((!(kEnvProbe) && (_e2647 > 0i)) && (_e2651 > _e2655)) && (!(kMobileFast) || (_e2659 < 110f))) {
                                            {
                                                loop {
                                                    let _e2669 = i_5;
                                                    let _e2670 = hl_count_w;
                                                    if !((_e2669 < _e2670)) {
                                                        break;
                                                    }
                                                    {
                                                        let _e2676 = i_5;
                                                        let _e2679 = headlights.beams[_e2676];
                                                        origin_1 = _e2679.origin_range.xyz;
                                                        let _e2683 = i_5;
                                                        let _e2686 = headlights.beams[_e2683];
                                                        range_1 = _e2686.origin_range.w;
                                                        let _e2690 = v_position_1;
                                                        let _e2691 = origin_1;
                                                        to_p_1 = (_e2690 - _e2691);
                                                        let _e2694 = to_p_1;
                                                        let _e2695 = to_p_1;
                                                        d2_1 = dot(_e2694, _e2695);
                                                        let _e2698 = d2_1;
                                                        let _e2699 = range_1;
                                                        let _e2700 = range_1;
                                                        let _e2703 = d2_1;
                                                        if ((_e2698 >= (_e2699 * _e2700)) || (_e2703 < 0.04f)) {
                                                            continue;
                                                        }
                                                        let _e2707 = i_5;
                                                        let _e2710 = headlights.beams[_e2707];
                                                        bdir = _e2710.dir_power.xyz;
                                                        let _e2714 = to_p_1;
                                                        let _e2715 = bdir;
                                                        if (dot(_e2714, _e2715) <= 0.15f) {
                                                            continue;
                                                        }
                                                        let _e2719 = i_5;
                                                        let _e2722 = headlights.beams[_e2719];
                                                        let _e2724 = v_position_1;
                                                        c_13 = (_e2722.proj * vec4<f32>(_e2724.x, _e2724.y, _e2724.z, 1f));
                                                        let _e2732 = c_13;
                                                        if (_e2732.w <= 0.05f) {
                                                            continue;
                                                        }
                                                        let _e2736 = c_13;
                                                        let _e2738 = c_13;
                                                        buv_1 = (((_e2736.xy / vec2(_e2738.w)) * 0.5f) + vec2(0.5f));
                                                        let _e2748 = buv_1;
                                                        let _e2752 = buv_1;
                                                        let _e2757 = buv_1;
                                                        let _e2762 = buv_1;
                                                        if ((((_e2748.x <= 0f) || (_e2752.x >= 1f)) || (_e2757.y <= 0f)) || (_e2762.y >= 1f)) {
                                                            continue;
                                                        }
                                                        let _e2767 = buv_1;
                                                        let _e2768 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e2767);
                                                        ck_1 = _e2768;
                                                        let _e2770 = ck_1;
                                                        let _e2772 = ck_1;
                                                        let _e2775 = ck_1;
                                                        let _e2778 = ck_1;
                                                        pattern = (max(max(_e2770.x, _e2772.y), _e2775.z) * max(_e2778.w, 0.25f));
                                                        let _e2784 = d2_1;
                                                        dist_1 = sqrt(_e2784);
                                                        let _e2788 = dist_1;
                                                        let _e2789 = range_1;
                                                        att_1 = pow(clamp((1f - (_e2788 / _e2789)), 0f, 1f), 1.35f);
                                                        let _e2800 = buv_1;
                                                        let _e2806 = buv_1;
                                                        let _e2813 = buv_1;
                                                        let _e2820 = buv_1;
                                                        edge_1 = (((smoothstep(0f, 0.08f, _e2800.x) * (1f - smoothstep(0.92f, 1f, _e2806.x))) * smoothstep(0f, 0.08f, _e2813.y)) * (1f - smoothstep(0.92f, 1f, _e2820.y)));
                                                        let _e2826 = to_p_1;
                                                        let _e2828 = dist_1;
                                                        l_w = vec3<f32>((-(_e2826) / vec3(_e2828)));
                                                        let _e2833 = nw;
                                                        let _e2834 = l_w;
                                                        nl_hl_1 = max(dot(_e2833, _e2834), 0f);
                                                        let _e2842 = n_geom;
                                                        let _e2843 = l_w;
                                                        let _e2848 = nl_hl_1;
                                                        facing_1 = (smoothstep(-0.05f, 0.02f, dot(_e2842, _e2843)) * mix(0.28f, 1f, _e2848));
                                                        let _e2852 = view;
                                                        let _e2853 = l_w;
                                                        let _e2854 = safe_half_vec(_e2852, _e2853);
                                                        h_hl = _e2854;
                                                        let _e2856 = nw;
                                                        let _e2857 = h_hl;
                                                        let _e2860 = safe_spec_pow(dot(_e2856, _e2857), 48f);
                                                        spec_hl = (f32(_e2860) * 0.65f);
                                                        let _e2865 = i_5;
                                                        let _e2868 = headlights.beams[_e2865];
                                                        let _e2871 = pattern;
                                                        let _e2872 = att_1;
                                                        let _e2874 = edge_1;
                                                        let _e2876 = i_5;
                                                        let _e2879 = headlights.beams[_e2876];
                                                        beam_c = (_e2868.color.xyz * (((_e2871 * _e2872) * _e2874) * _e2879.dir_power.w));
                                                        let _e2885 = hl_w_sum;
                                                        let _e2886 = beam_c;
                                                        let _e2891 = facing_1;
                                                        let _e2893 = spec_hl;
                                                        let _e2897 = fresnel;
                                                        hl_w_sum = (_e2885 + (_e2886 * ((vec3<f32>(0.08f, 0.14f, 0.15f) * _e2891) + (vec3(_e2893) * (0.35f + (0.65f * _e2897))))));
                                                    }
                                                    continuing {
                                                        let _e2673 = i_5;
                                                        i_5 = (_e2673 + 1i);
                                                    }
                                                }
                                                let _e2904 = w_col;
                                                let _e2905 = hl_w_sum;
                                                let _e2906 = hl_night_w;
                                                w_col = (_e2904 + (_e2905 * _e2906));
                                            }
                                        }
                                        let _e2909 = w_col;
                                        let _e2910 = draw;
                                        w_col = (_e2909 * _e2910.up.w);
                                        let _e2914 = w_col;
                                        let _e2915 = v_position_1;
                                        let _e2916 = up_10;
                                        let _e2917 = sun_8;
                                        let _e2918 = apply_haze(_e2914, _e2915, _e2916, _e2917);
                                        w_col = _e2918;
                                        let _e2919 = w_col;
                                        let _e2920 = out_rgb(_e2919);
                                        w_enc = _e2920;
                                        let _e2922 = has_authored_flow_uv;
                                        let _e2924 = v_colour_1;
                                        let _e2929 = v_colour_1;
                                        let _e2934 = v_colour_1;
                                        let _e2939 = v_colour_1;
                                        is_fallback_water = ((((!(_e2922) && (_e2924.x > 0.995f)) && (_e2929.y > 0.995f)) && (_e2934.z > 0.995f)) && (_e2939.w > 0.995f));
                                        let _e2945 = is_fallback_water;
                                        if _e2945 {
                                            local_55 = 0.72f;
                                        } else {
                                            let _e2947 = v_colour_1;
                                            local_55 = clamp(_e2947.y, 0f, 1f);
                                        }
                                        let _e2953 = local_55;
                                        base_opac = _e2953;
                                        let _e2955 = base_opac;
                                        let _e2957 = fresnel;
                                        wa = clamp(mix(_e2955, 1f, _e2957), 0f, 1f);
                                        let _e2963 = blend_2;
                                        let _e2965 = wa;
                                        if ((_e2963 == kAlpha) && (_e2965 < 0.004f)) {
                                            discard;
                                        }
                                        let _e2969 = blend_2;
                                        if (_e2969 == kAlpha) {
                                            let _e2971 = w_enc;
                                            let _e2972 = wa;
                                            let _e2973 = (_e2971 * _e2972);
                                            let _e2974 = wa;
                                            local_56 = vec4<f32>(_e2973.x, _e2973.y, _e2973.z, _e2974);
                                        } else {
                                            let _e2979 = w_enc;
                                            local_56 = vec4<f32>(_e2979.x, _e2979.y, _e2979.z, 1f);
                                        }
                                        let _e2986 = local_56;
                                        out_color = _e2986;
                                        return;
                                    }
                                } else {
                                    {
                                        let _e3004 = v_uv0_1;
                                        let _e3005 = draw;
                                        uv_b_saved = (_e3004 * _e3005.tint.zw);
                                        let _e3021 = flags;
                                        if ((_e3021 & kFlagTextured) != 0u) {
                                            {
                                                let _e3032 = frame;
                                                hex_global = ((((kEnableHexTiling && (kWorldPassMode != 2i)) && !(kEnvProbe)) && !(kMobileFast)) && (_e3032.shadow_bias.z > 0.5f));
                                                let _e3039 = hex_global;
                                                let _e3040 = flags;
                                                let _e3048 = flags;
                                                if ((_e3039 && ((_e3040 & 12u) != 0u)) && ((_e3048 & 1048608u) == 0u)) {
                                                    {
                                                        let _e3058 = n_geom;
                                                        let _e3059 = up_10;
                                                        ny_w = smoothstep(0.72f, 0.84f, abs(dot(_e3058, _e3059)));
                                                        let _e3067 = eye_dist;
                                                        dist_w = (1f - smoothstep(180f, 220f, f32(_e3067)));
                                                        let _e3072 = ny_w;
                                                        let _e3073 = dist_w;
                                                        hex_blend = (_e3072 * _e3073);
                                                    }
                                                }
                                                let _e3075 = hex_blend;
                                                use_hex = (_e3075 > 0.001f);
                                                let _e3078 = v_uv0_1;
                                                let _e3079 = draw;
                                                uv_a = (_e3078 * _e3079.tint.xy);
                                                let _e3084 = hex_global;
                                                if _e3084 {
                                                    {
                                                        let _e3085 = uv0_dx_quad;
                                                        let _e3086 = draw;
                                                        uv_a_dx = (_e3085 * _e3086.tint.xy);
                                                        let _e3091 = uv0_dy_quad;
                                                        let _e3092 = draw;
                                                        uv_a_dy = (_e3091 * _e3092.tint.xy);
                                                        let _e3097 = use_hex;
                                                        if _e3097 {
                                                            {
                                                                loop {
                                                                    {
                                                                        let _e3099 = uv_a;
                                                                        let _e3102 = hex_tile_setup(_e3099, (&_bw));
                                                                        hex_a = _e3102;
                                                                        let _e3103 = hex_a;
                                                                        let _e3105 = hex_a;
                                                                        let _e3107 = uv_a_dx;
                                                                        let _e3108 = hex_rot_v(_e3105.cs1_, _e3107);
                                                                        let _e3109 = hex_a;
                                                                        let _e3111 = uv_a_dy;
                                                                        let _e3112 = hex_rot_v(_e3109.cs1_, _e3111);
                                                                        let _e3113 = textureSampleGrad(albedo_tex, albedo_smp, _e3103.uv1_, _e3108, _e3112);
                                                                        _c1_ = _e3113;
                                                                        let _e3115 = hex_a;
                                                                        let _e3117 = hex_a;
                                                                        let _e3119 = uv_a_dx;
                                                                        let _e3120 = hex_rot_v(_e3117.cs2_, _e3119);
                                                                        let _e3121 = hex_a;
                                                                        let _e3123 = uv_a_dy;
                                                                        let _e3124 = hex_rot_v(_e3121.cs2_, _e3123);
                                                                        let _e3125 = textureSampleGrad(albedo_tex, albedo_smp, _e3115.uv2_, _e3120, _e3124);
                                                                        _c2_ = _e3125;
                                                                        let _e3127 = hex_a;
                                                                        let _e3129 = hex_a;
                                                                        let _e3131 = uv_a_dx;
                                                                        let _e3132 = hex_rot_v(_e3129.cs3_, _e3131);
                                                                        let _e3133 = hex_a;
                                                                        let _e3135 = uv_a_dy;
                                                                        let _e3136 = hex_rot_v(_e3133.cs3_, _e3135);
                                                                        let _e3137 = textureSampleGrad(albedo_tex, albedo_smp, _e3127.uv3_, _e3132, _e3136);
                                                                        _c3_ = _e3137;
                                                                        let _e3139 = _c1_;
                                                                        let _e3140 = _c2_;
                                                                        let _e3141 = _c3_;
                                                                        let _e3142 = _bw;
                                                                        let _e3143 = hex_tile_weights(_e3139, _e3140, _e3141, _e3142);
                                                                        hex_w_a = _e3143;
                                                                        let _e3144 = _c1_;
                                                                        let _e3145 = hex_w_a;
                                                                        let _e3148 = _c2_;
                                                                        let _e3149 = hex_w_a;
                                                                        let _e3153 = _c3_;
                                                                        let _e3154 = hex_w_a;
                                                                        t_1 = (((_e3144 * _e3145.x) + (_e3148 * _e3149.y)) + (_e3153 * _e3154.z));
                                                                    }
                                                                    if true {
                                                                        break;
                                                                    }
                                                                }
                                                                let _e3160 = hex_blend;
                                                                if (_e3160 < 0.999f) {
                                                                    {
                                                                        let _e3163 = uv_a;
                                                                        let _e3164 = uv_a_dx;
                                                                        let _e3165 = uv_a_dy;
                                                                        let _e3166 = textureSampleGrad(albedo_tex, albedo_smp, _e3163, _e3164, _e3165);
                                                                        let _e3167 = t_1;
                                                                        let _e3168 = hex_blend;
                                                                        t_1 = mix(_e3166, _e3167, vec4(_e3168));
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e3171 = uv_a;
                                                                let _e3172 = uv_a_dx;
                                                                let _e3173 = uv_a_dy;
                                                                let _e3174 = textureSampleGrad(albedo_tex, albedo_smp, _e3171, _e3172, _e3173);
                                                                t_1 = _e3174;
                                                            }
                                                        }
                                                    }
                                                } else {
                                                    {
                                                        let _e3177 = have_early_cutout;
                                                        if ((kWorldPassMode == 2i) && _e3177) {
                                                            let _e3179 = early_cutout_t;
                                                            local_57 = _e3179;
                                                        } else {
                                                            let _e3180 = uv_a;
                                                            let _e3181 = textureSample(albedo_tex, albedo_smp, _e3180);
                                                            local_57 = _e3181;
                                                        }
                                                        let _e3183 = local_57;
                                                        t_1 = _e3183;
                                                    }
                                                }
                                                let _e3186 = flags;
                                                if ((kWorldPassMode != 2i) && ((_e3186 & 12u) != 0u)) {
                                                    {
                                                        let _e3194 = v_uv0_1;
                                                        let _e3195 = draw;
                                                        uv_b = (_e3194 * _e3195.tint.zw);
                                                        let _e3200 = uv_b;
                                                        uv_b_saved = _e3200;
                                                        let _e3202 = hex_global;
                                                        if _e3202 {
                                                            {
                                                                let _e3203 = uv0_dx_quad;
                                                                let _e3204 = draw;
                                                                uv_b_dx = (_e3203 * _e3204.tint.zw);
                                                                let _e3209 = uv0_dy_quad;
                                                                let _e3210 = draw;
                                                                uv_b_dy = (_e3209 * _e3210.tint.zw);
                                                                let _e3215 = use_hex;
                                                                if _e3215 {
                                                                    {
                                                                        loop {
                                                                            {
                                                                                let _e3217 = uv_b;
                                                                                let _e3220 = hex_tile_setup(_e3217, (&_bw_1));
                                                                                hex_b = _e3220;
                                                                                let _e3221 = hex_b;
                                                                                let _e3223 = hex_b;
                                                                                let _e3225 = uv_b_dx;
                                                                                let _e3226 = hex_rot_v(_e3223.cs1_, _e3225);
                                                                                let _e3227 = hex_b;
                                                                                let _e3229 = uv_b_dy;
                                                                                let _e3230 = hex_rot_v(_e3227.cs1_, _e3229);
                                                                                let _e3231 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3221.uv1_, _e3226, _e3230);
                                                                                _c1_1 = _e3231;
                                                                                let _e3233 = hex_b;
                                                                                let _e3235 = hex_b;
                                                                                let _e3237 = uv_b_dx;
                                                                                let _e3238 = hex_rot_v(_e3235.cs2_, _e3237);
                                                                                let _e3239 = hex_b;
                                                                                let _e3241 = uv_b_dy;
                                                                                let _e3242 = hex_rot_v(_e3239.cs2_, _e3241);
                                                                                let _e3243 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3233.uv2_, _e3238, _e3242);
                                                                                _c2_1 = _e3243;
                                                                                let _e3245 = hex_b;
                                                                                let _e3247 = hex_b;
                                                                                let _e3249 = uv_b_dx;
                                                                                let _e3250 = hex_rot_v(_e3247.cs3_, _e3249);
                                                                                let _e3251 = hex_b;
                                                                                let _e3253 = uv_b_dy;
                                                                                let _e3254 = hex_rot_v(_e3251.cs3_, _e3253);
                                                                                let _e3255 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3245.uv3_, _e3250, _e3254);
                                                                                _c3_1 = _e3255;
                                                                                let _e3257 = _c1_1;
                                                                                let _e3258 = _c2_1;
                                                                                let _e3259 = _c3_1;
                                                                                let _e3260 = _bw_1;
                                                                                let _e3261 = hex_tile_weights(_e3257, _e3258, _e3259, _e3260);
                                                                                hex_w_b = _e3261;
                                                                                let _e3262 = _c1_1;
                                                                                let _e3263 = hex_w_b;
                                                                                let _e3266 = _c2_1;
                                                                                let _e3267 = hex_w_b;
                                                                                let _e3271 = _c3_1;
                                                                                let _e3272 = hex_w_b;
                                                                                b_2 = (((_e3262 * _e3263.x) + (_e3266 * _e3267.y)) + (_e3271 * _e3272.z));
                                                                            }
                                                                            if true {
                                                                                break;
                                                                            }
                                                                        }
                                                                        let _e3278 = hex_blend;
                                                                        if (_e3278 < 0.999f) {
                                                                            {
                                                                                let _e3281 = uv_b;
                                                                                let _e3282 = uv_b_dx;
                                                                                let _e3283 = uv_b_dy;
                                                                                let _e3284 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3281, _e3282, _e3283);
                                                                                let _e3285 = b_2;
                                                                                let _e3286 = hex_blend;
                                                                                b_2 = mix(_e3284, _e3285, vec4(_e3286));
                                                                            }
                                                                        }
                                                                    }
                                                                } else {
                                                                    {
                                                                        let _e3289 = uv_b;
                                                                        let _e3290 = uv_b_dx;
                                                                        let _e3291 = uv_b_dy;
                                                                        let _e3292 = textureSampleGrad(layer_b_tex, layer_b_smp, _e3289, _e3290, _e3291);
                                                                        b_2 = _e3292;
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e3293 = uv_b;
                                                                let _e3294 = textureSample(layer_b_tex, layer_b_smp, _e3293);
                                                                b_2 = _e3294;
                                                            }
                                                        }
                                                        let _e3295 = flags;
                                                        if ((_e3295 & kFlagSplat) != 0u) {
                                                            {
                                                                let _e3299 = v_uv1_1;
                                                                let _e3300 = textureSample(splat_map_tex, splat_map_smp, _e3299);
                                                                sp = _e3300;
                                                                let _e3302 = sp;
                                                                layer_b_w = clamp(_e3302.x, 0f, 1f);
                                                                let _e3307 = t_1;
                                                                let _e3308 = b_2;
                                                                let _e3309 = layer_b_w;
                                                                t_1 = mix(_e3307, _e3308, vec4(_e3309));
                                                                let _e3312 = flags;
                                                                if ((_e3312 & kFlagLayerC) != 0u) {
                                                                    {
                                                                        let _e3316 = draw;
                                                                        tc = unpack2x16float(bitcast<u32>(_e3316.params.w));
                                                                        let _e3322 = tc;
                                                                        if (abs(_e3322.x) < 0.0001f) {
                                                                            let _e3328 = draw;
                                                                            tc.x = _e3328.tint.z;
                                                                        }
                                                                        let _e3331 = tc;
                                                                        if (abs(_e3331.y) < 0.0001f) {
                                                                            let _e3337 = draw;
                                                                            tc.y = _e3337.tint.w;
                                                                        }
                                                                        let _e3340 = v_uv0_1;
                                                                        let _e3341 = tc;
                                                                        uv_c = (_e3340 * _e3341);
                                                                        let _e3345 = hex_global;
                                                                        if _e3345 {
                                                                            {
                                                                                let _e3346 = uv0_dx_quad;
                                                                                let _e3347 = tc;
                                                                                uv_c_dx = (_e3346 * _e3347);
                                                                                let _e3350 = uv0_dy_quad;
                                                                                let _e3351 = tc;
                                                                                uv_c_dy = (_e3350 * _e3351);
                                                                                let _e3354 = use_hex;
                                                                                if _e3354 {
                                                                                    {
                                                                                        loop {
                                                                                            {
                                                                                                loop {
                                                                                                    {
                                                                                                        let _e3358 = uv_c;
                                                                                                        let _e3361 = hex_tile_setup(_e3358, (&_bw_2));
                                                                                                        _hs = _e3361;
                                                                                                        let _e3362 = _hs;
                                                                                                        let _e3364 = _hs;
                                                                                                        let _e3366 = uv_c_dx;
                                                                                                        let _e3367 = hex_rot_v(_e3364.cs1_, _e3366);
                                                                                                        let _e3368 = _hs;
                                                                                                        let _e3370 = uv_c_dy;
                                                                                                        let _e3371 = hex_rot_v(_e3368.cs1_, _e3370);
                                                                                                        let _e3372 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3362.uv1_, _e3367, _e3371);
                                                                                                        _c1_2 = _e3372;
                                                                                                        let _e3374 = _hs;
                                                                                                        let _e3376 = _hs;
                                                                                                        let _e3378 = uv_c_dx;
                                                                                                        let _e3379 = hex_rot_v(_e3376.cs2_, _e3378);
                                                                                                        let _e3380 = _hs;
                                                                                                        let _e3382 = uv_c_dy;
                                                                                                        let _e3383 = hex_rot_v(_e3380.cs2_, _e3382);
                                                                                                        let _e3384 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3374.uv2_, _e3379, _e3383);
                                                                                                        _c2_2 = _e3384;
                                                                                                        let _e3386 = _hs;
                                                                                                        let _e3388 = _hs;
                                                                                                        let _e3390 = uv_c_dx;
                                                                                                        let _e3391 = hex_rot_v(_e3388.cs3_, _e3390);
                                                                                                        let _e3392 = _hs;
                                                                                                        let _e3394 = uv_c_dy;
                                                                                                        let _e3395 = hex_rot_v(_e3392.cs3_, _e3394);
                                                                                                        let _e3396 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3386.uv3_, _e3391, _e3395);
                                                                                                        _c3_2 = _e3396;
                                                                                                        let _e3398 = _c1_2;
                                                                                                        let _e3399 = _c2_2;
                                                                                                        let _e3400 = _c3_2;
                                                                                                        let _e3401 = _bw_2;
                                                                                                        let _e3402 = hex_tile_weights(_e3398, _e3399, _e3400, _e3401);
                                                                                                        _hw = _e3402;
                                                                                                        let _e3403 = _c1_2;
                                                                                                        let _e3404 = _hw;
                                                                                                        let _e3407 = _c2_2;
                                                                                                        let _e3408 = _hw;
                                                                                                        let _e3412 = _c3_2;
                                                                                                        let _e3413 = _hw;
                                                                                                        c_14 = (((_e3403 * _e3404.x) + (_e3407 * _e3408.y)) + (_e3412 * _e3413.z));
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
                                                                                        let _e3421 = hex_blend;
                                                                                        if (_e3421 < 0.999f) {
                                                                                            {
                                                                                                let _e3424 = uv_c;
                                                                                                let _e3425 = uv_c_dx;
                                                                                                let _e3426 = uv_c_dy;
                                                                                                let _e3427 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3424, _e3425, _e3426);
                                                                                                let _e3428 = c_14;
                                                                                                let _e3429 = hex_blend;
                                                                                                c_14 = mix(_e3427, _e3428, vec4(_e3429));
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                } else {
                                                                                    {
                                                                                        let _e3432 = uv_c;
                                                                                        let _e3433 = uv_c_dx;
                                                                                        let _e3434 = uv_c_dy;
                                                                                        let _e3435 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3432, _e3433, _e3434);
                                                                                        c_14 = _e3435;
                                                                                    }
                                                                                }
                                                                            }
                                                                        } else {
                                                                            {
                                                                                let _e3436 = uv_c;
                                                                                let _e3437 = textureSample(layer_c_tex, layer_c_smp, _e3436);
                                                                                c_14 = _e3437;
                                                                            }
                                                                        }
                                                                        let _e3438 = sp;
                                                                        let _e3440 = c_14;
                                                                        wc = clamp((_e3438.y * _e3440.w), 0f, 1f);
                                                                        let _e3447 = wc;
                                                                        layer_c_w = _e3447;
                                                                        let _e3448 = t_1;
                                                                        let _e3449 = c_14;
                                                                        let _e3450 = wc;
                                                                        t_1 = mix(_e3448, _e3449, vec4(_e3450));
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e3457 = eye_dist;
                                                                let _e3462 = flags;
                                                                let _e3467 = flags;
                                                                if (((!(kEnvProbe) && (!(kMobileFast) || (_e3457 < 50f))) && ((_e3462 & kFlagRoad) != 0u)) && ((_e3467 & kFlagRoadNoise) != 0u)) {
                                                                    {
                                                                        let _e3472 = v_uv0_1;
                                                                        let _e3475 = textureSample(splat_map_tex, splat_map_smp, (_e3472 * 0.5f));
                                                                        road_noise_luma = dot(_e3475.xyz, vec3<f32>(0.299f, 0.587f, 0.114f));
                                                                        let _e3482 = road_noise_luma;
                                                                        noise_edge = ((_e3482 - 0.5f) * 0.3f);
                                                                    }
                                                                }
                                                                let _e3487 = v_colour_1;
                                                                raw_b = clamp(_e3487.x, 0f, 1f);
                                                                let _e3495 = raw_b;
                                                                let _e3500 = raw_b;
                                                                edge_mask_b = (smoothstep(0f, 0.12f, _e3495) * (1f - smoothstep(0.88f, 1f, _e3500)));
                                                                let _e3505 = raw_b;
                                                                let _e3506 = noise_edge;
                                                                let _e3507 = edge_mask_b;
                                                                layer_b_w = clamp((_e3505 + (_e3506 * _e3507)), 0f, 1f);
                                                                let _e3513 = t_1;
                                                                let _e3514 = b_2;
                                                                let _e3515 = layer_b_w;
                                                                t_1 = mix(_e3513, _e3514, vec4(_e3515));
                                                                let _e3518 = flags;
                                                                if ((_e3518 & kFlagLayerC) != 0u) {
                                                                    {
                                                                        let _e3522 = draw;
                                                                        tc_1 = unpack2x16float(bitcast<u32>(_e3522.params.w));
                                                                        let _e3528 = tc_1;
                                                                        if (abs(_e3528.x) < 0.0001f) {
                                                                            let _e3534 = draw;
                                                                            tc_1.x = _e3534.tint.z;
                                                                        }
                                                                        let _e3537 = tc_1;
                                                                        if (abs(_e3537.y) < 0.0001f) {
                                                                            let _e3543 = draw;
                                                                            tc_1.y = _e3543.tint.w;
                                                                        }
                                                                        let _e3546 = v_uv0_1;
                                                                        let _e3547 = tc_1;
                                                                        uv_c_1 = (_e3546 * _e3547);
                                                                        let _e3551 = hex_global;
                                                                        if _e3551 {
                                                                            {
                                                                                let _e3552 = uv0_dx_quad;
                                                                                let _e3553 = tc_1;
                                                                                uv_c_dx_1 = (_e3552 * _e3553);
                                                                                let _e3556 = uv0_dy_quad;
                                                                                let _e3557 = tc_1;
                                                                                uv_c_dy_1 = (_e3556 * _e3557);
                                                                                let _e3560 = use_hex;
                                                                                if _e3560 {
                                                                                    {
                                                                                        loop {
                                                                                            {
                                                                                                loop {
                                                                                                    {
                                                                                                        let _e3564 = uv_c_1;
                                                                                                        let _e3567 = hex_tile_setup(_e3564, (&_bw_3));
                                                                                                        _hs_1 = _e3567;
                                                                                                        let _e3568 = _hs_1;
                                                                                                        let _e3570 = _hs_1;
                                                                                                        let _e3572 = uv_c_dx_1;
                                                                                                        let _e3573 = hex_rot_v(_e3570.cs1_, _e3572);
                                                                                                        let _e3574 = _hs_1;
                                                                                                        let _e3576 = uv_c_dy_1;
                                                                                                        let _e3577 = hex_rot_v(_e3574.cs1_, _e3576);
                                                                                                        let _e3578 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3568.uv1_, _e3573, _e3577);
                                                                                                        _c1_3 = _e3578;
                                                                                                        let _e3580 = _hs_1;
                                                                                                        let _e3582 = _hs_1;
                                                                                                        let _e3584 = uv_c_dx_1;
                                                                                                        let _e3585 = hex_rot_v(_e3582.cs2_, _e3584);
                                                                                                        let _e3586 = _hs_1;
                                                                                                        let _e3588 = uv_c_dy_1;
                                                                                                        let _e3589 = hex_rot_v(_e3586.cs2_, _e3588);
                                                                                                        let _e3590 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3580.uv2_, _e3585, _e3589);
                                                                                                        _c2_3 = _e3590;
                                                                                                        let _e3592 = _hs_1;
                                                                                                        let _e3594 = _hs_1;
                                                                                                        let _e3596 = uv_c_dx_1;
                                                                                                        let _e3597 = hex_rot_v(_e3594.cs3_, _e3596);
                                                                                                        let _e3598 = _hs_1;
                                                                                                        let _e3600 = uv_c_dy_1;
                                                                                                        let _e3601 = hex_rot_v(_e3598.cs3_, _e3600);
                                                                                                        let _e3602 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3592.uv3_, _e3597, _e3601);
                                                                                                        _c3_3 = _e3602;
                                                                                                        let _e3604 = _c1_3;
                                                                                                        let _e3605 = _c2_3;
                                                                                                        let _e3606 = _c3_3;
                                                                                                        let _e3607 = _bw_3;
                                                                                                        let _e3608 = hex_tile_weights(_e3604, _e3605, _e3606, _e3607);
                                                                                                        _hw_1 = _e3608;
                                                                                                        let _e3609 = _c1_3;
                                                                                                        let _e3610 = _hw_1;
                                                                                                        let _e3613 = _c2_3;
                                                                                                        let _e3614 = _hw_1;
                                                                                                        let _e3618 = _c3_3;
                                                                                                        let _e3619 = _hw_1;
                                                                                                        c_15 = (((_e3609 * _e3610.x) + (_e3613 * _e3614.y)) + (_e3618 * _e3619.z));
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
                                                                                        let _e3627 = hex_blend;
                                                                                        if (_e3627 < 0.999f) {
                                                                                            {
                                                                                                let _e3630 = uv_c_1;
                                                                                                let _e3631 = uv_c_dx_1;
                                                                                                let _e3632 = uv_c_dy_1;
                                                                                                let _e3633 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3630, _e3631, _e3632);
                                                                                                let _e3634 = c_15;
                                                                                                let _e3635 = hex_blend;
                                                                                                c_15 = mix(_e3633, _e3634, vec4(_e3635));
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                } else {
                                                                                    {
                                                                                        let _e3638 = uv_c_1;
                                                                                        let _e3639 = uv_c_dx_1;
                                                                                        let _e3640 = uv_c_dy_1;
                                                                                        let _e3641 = textureSampleGrad(layer_c_tex, layer_c_smp, _e3638, _e3639, _e3640);
                                                                                        c_15 = _e3641;
                                                                                    }
                                                                                }
                                                                            }
                                                                        } else {
                                                                            {
                                                                                let _e3642 = uv_c_1;
                                                                                let _e3643 = textureSample(layer_c_tex, layer_c_smp, _e3642);
                                                                                c_15 = _e3643;
                                                                            }
                                                                        }
                                                                        let _e3644 = v_colour_1;
                                                                        raw_c = clamp(_e3644.y, 0f, 1f);
                                                                        let _e3652 = raw_c;
                                                                        let _e3657 = raw_c;
                                                                        edge_mask_c = (smoothstep(0f, 0.12f, _e3652) * (1f - smoothstep(0.88f, 1f, _e3657)));
                                                                        let _e3662 = raw_c;
                                                                        let _e3663 = noise_edge;
                                                                        let _e3664 = edge_mask_c;
                                                                        layer_c_w = clamp((_e3662 + (_e3663 * _e3664)), 0f, 1f);
                                                                        let _e3670 = t_1;
                                                                        let _e3671 = c_15;
                                                                        let _e3672 = layer_c_w;
                                                                        t_1 = mix(_e3670, _e3671, vec4(_e3672));
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e3679 = flags;
                                                if (((kWorldPassMode != 2i) && !(kEnvProbe)) && ((_e3679 & kFlagRoad) != 0u)) {
                                                    {
                                                        let _e3684 = flags;
                                                        let _e3689 = eye_dist;
                                                        if (((_e3684 & kFlagRoadNoise) != 0u) && (!(kMobileFast) || (_e3689 < 50f))) {
                                                            {
                                                                let _e3694 = road_noise_luma;
                                                                if (_e3694 >= 0f) {
                                                                    let _e3697 = road_noise_luma;
                                                                    local_58 = _e3697;
                                                                } else {
                                                                    let _e3698 = v_uv0_1;
                                                                    let _e3701 = textureSample(splat_map_tex, splat_map_smp, (_e3698 * 0.5f));
                                                                    local_58 = dot(_e3701.xyz, vec3<f32>(0.299f, 0.587f, 0.114f));
                                                                }
                                                                let _e3709 = local_58;
                                                                rn_spec = _e3709;
                                                                let _e3711 = road_spec_mod;
                                                                let _e3714 = rn_spec;
                                                                road_spec_mod = (_e3711 * mix(0.88f, 1.12f, _e3714));
                                                            }
                                                        }
                                                        let _e3717 = flags;
                                                        let _e3722 = eye_dist;
                                                        if (((_e3717 & kFlagRoadModulate) != 0u) && (!(kMobileFast) || (_e3722 < 85f))) {
                                                            {
                                                                let _e3727 = v_uv1_1;
                                                                let _e3728 = textureSample(spec_map_tex, spec_map_smp, _e3727);
                                                                r_mod = _e3728.xyz;
                                                                let _e3731 = t_1;
                                                                let _e3733 = t_1;
                                                                let _e3739 = r_mod;
                                                                let _e3746 = (_e3733.xyz * clamp(mix(vec3(0.82f), vec3(1.16f), _e3739), vec3(0.75f), vec3(1.22f)));
                                                                t_1.x = _e3746.x;
                                                                t_1.y = _e3746.y;
                                                                t_1.z = _e3746.z;
                                                                let _e3753 = road_spec_mod;
                                                                let _e3756 = r_mod;
                                                                road_spec_mod = (_e3753 * mix(0.86f, 1.14f, dot(_e3756, vec3(0.3333f))));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e3762 = flags;
                                                if ((_e3762 & kFlagVertexLit) != 0u) {
                                                    {
                                                        let _e3766 = v_colour_1;
                                                        vc = max(_e3766.xyz, vec3(0f));
                                                        let _e3772 = t_1;
                                                        let _e3774 = t_1;
                                                        if kMobileFast {
                                                            let _e3776 = vc;
                                                            let _e3777 = vc;
                                                            local_59 = (_e3776 * _e3777);
                                                        } else {
                                                            let _e3779 = vc;
                                                            local_59 = pow(_e3779, vec3(2.2f));
                                                        }
                                                        let _e3784 = local_59;
                                                        let _e3785 = (_e3774.xyz * _e3784);
                                                        t_1.x = _e3785.x;
                                                        t_1.y = _e3785.y;
                                                        t_1.z = _e3785.z;
                                                    }
                                                }
                                            }
                                        } else {
                                            let _e3792 = flags;
                                            if ((_e3792 & kFlagVertexLit) != 0u) {
                                                {
                                                    let _e3796 = v_colour_1;
                                                    vc_1 = max(_e3796.xyz, vec3(0f));
                                                    if kMobileFast {
                                                        let _e3802 = vc_1;
                                                        let _e3803 = vc_1;
                                                        local_60 = (_e3802 * _e3803);
                                                    } else {
                                                        let _e3805 = vc_1;
                                                        local_60 = pow(_e3805, vec3(2.2f));
                                                    }
                                                    let _e3810 = local_60;
                                                    let _e3811 = draw;
                                                    let _e3814 = (_e3810 * _e3811.tint.xyz);
                                                    let _e3815 = v_colour_1;
                                                    t_1 = vec4<f32>(_e3814.x, _e3814.y, _e3814.z, _e3815.w);
                                                }
                                            } else {
                                                {
                                                    let _e3821 = draw;
                                                    let _e3823 = _e3821.tint.xyz;
                                                    t_1 = vec4<f32>(_e3823.x, _e3823.y, _e3823.z, 1f);
                                                }
                                            }
                                        }
                                        let _e3834 = blend_2;
                                        if (((kWorldPassMode == 3i) || (kWorldPassMode == 5i)) && (_e3834 == kAdditive)) {
                                            {
                                                let _e3837 = t_1;
                                                add_col = _e3837;
                                                let _e3839 = flags;
                                                let _e3843 = flags;
                                                let _e3848 = flags;
                                                if ((((_e3839 & kFlagTextured) != 0u) && ((_e3843 & kFlagVertexBlend) != 0u)) && ((_e3848 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e3853 = frame;
                                                        t_sec_1 = _e3853.env_basis_x.w;
                                                        let _e3857 = v_uv0_1;
                                                        let _e3858 = draw;
                                                        base_uv = (_e3857 * _e3858.tint.xy);
                                                        let _e3863 = base_uv;
                                                        let _e3865 = t_sec_1;
                                                        let _e3871 = textureSample(albedo_tex, albedo_smp, (_e3863 + vec2<f32>(0f, (-(_e3865) * 0.78f))));
                                                        f1_ = _e3871;
                                                        let _e3873 = base_uv;
                                                        let _e3879 = t_sec_1;
                                                        let _e3885 = textureSample(albedo_tex, albedo_smp, ((_e3873 * vec2<f32>(1.12f, 0.92f)) + vec2<f32>(0.17f, (-(_e3879) * 1.24f))));
                                                        f2_ = _e3885;
                                                        let _e3887 = f1_;
                                                        let _e3889 = f2_;
                                                        let _e3893 = mix(_e3887.xyz, _e3889.xyz, vec3(0.42f));
                                                        let _e3894 = f1_;
                                                        let _e3896 = f2_;
                                                        add_col = vec4<f32>(_e3893.x, _e3893.y, _e3893.z, clamp(max(_e3894.w, (_e3896.w * 0.85f)), 0f, 1f));
                                                        let _e3908 = v_uv0_1;
                                                        let _e3909 = draw;
                                                        let _e3914 = t_sec_1;
                                                        let _e3920 = textureSample(layer_b_tex, layer_b_smp, ((_e3908 * _e3909.tint.zw) + vec2<f32>(0f, (-(_e3914) * 0.45f))));
                                                        op = _e3920;
                                                        let _e3923 = add_col;
                                                        let _e3925 = op;
                                                        if (_e3925.w < 0.99f) {
                                                            let _e3929 = op;
                                                            local_61 = _e3929.w;
                                                        } else {
                                                            let _e3931 = op;
                                                            local_61 = dot(_e3931.xyz, vec3(0.3333f));
                                                        }
                                                        let _e3937 = local_61;
                                                        add_col.w = (_e3923.w * clamp(_e3937, 0f, 1f));
                                                        let _e3945 = up_10;
                                                        let _e3946 = sun_8;
                                                        sun_above_a = smoothstep(-0.04f, 0.16f, dot(_e3945, _e3946));
                                                        let _e3950 = sky_col;
                                                        let _e3953 = sun_col;
                                                        let _e3955 = sun_above_a;
                                                        foam_lit = ((_e3950 * 0.78f) + (_e3953 * (0.48f * _e3955)));
                                                        let _e3960 = add_col;
                                                        let _e3962 = add_col;
                                                        let _e3964 = foam_lit;
                                                        let _e3970 = (_e3962.xyz * clamp(_e3964, vec3(0.04f), vec3(1.15f)));
                                                        add_col.x = _e3970.x;
                                                        add_col.y = _e3970.y;
                                                        add_col.z = _e3970.z;
                                                    }
                                                }
                                                let _e3977 = add_col;
                                                let _e3979 = add_col;
                                                let _e3982 = v_colour_1;
                                                let _e3985 = draw;
                                                let _e3989 = v_position_1;
                                                let _e3990 = up_10;
                                                let _e3991 = haze_transmittance(_e3989, _e3990);
                                                add_lin = ((((_e3977.xyz * _e3979.w) * _e3982.w) * _e3985.up.w) * _e3991);
                                                let _e3994 = add_lin;
                                                let _e3995 = out_rgb(_e3994);
                                                out_color = vec4<f32>(_e3995.x, _e3995.y, _e3995.z, 0f);
                                                return;
                                            }
                                        } else {
                                            {
                                                let _e4006 = blend_2;
                                                if (((kWorldPassMode == 2i) || (kWorldPassMode == 3i)) && (_e4006 == kCoverage)) {
                                                    {
                                                        let _e4011 = have_early_cutout;
                                                        if ((kWorldPassMode == 2i) && _e4011) {
                                                            {
                                                                let _e4013 = early_a2c_alpha;
                                                                a2c_alpha = _e4013;
                                                            }
                                                        } else {
                                                            {
                                                                let _e4014 = t_1;
                                                                let _e4016 = fwidth(_e4014.w);
                                                                a_fw = clamp(max(_e4016, 0.0001f), 0.015f, 0.16f);
                                                                let _e4023 = t_1;
                                                                if (_e4023.w >= 0.85f) {
                                                                    local_62 = 1f;
                                                                } else {
                                                                    let _e4028 = t_1;
                                                                    let _e4032 = a_fw;
                                                                    local_62 = clamp((((_e4028.w - 0.42f) / _e4032) + 0.5f), 0f, 1f);
                                                                }
                                                                let _e4040 = local_62;
                                                                a2c_alpha = _e4040;
                                                                let _e4041 = flags;
                                                                let _e4045 = t_1;
                                                                let _e4050 = a2c_alpha;
                                                                if ((((_e4041 & kFlagAlphaTest) != 0u) && (_e4045.w < 0.42f)) || (_e4050 <= 0.004f)) {
                                                                    discard;
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e4054 = flags;
                                                if ((_e4054 & kFlagBillboard) != 0u) {
                                                    let _e4058 = t_1;
                                                    let _e4060 = t_1;
                                                    let _e4063 = v_colour_1;
                                                    let _e4072 = (_e4060.xyz * (1.85f * pow(max(_e4063.xyz, vec3(0f)), vec3(1.35f))));
                                                    t_1.x = _e4072.x;
                                                    t_1.y = _e4072.y;
                                                    t_1.z = _e4072.z;
                                                }
                                                let _e4079 = n_geom;
                                                n_16 = _e4079;
                                                let _e4086 = flags;
                                                let _e4091 = flags;
                                                let _e4096 = flags;
                                                let _e4104 = flags;
                                                if (((((!(kEnvProbe) && !(kMobileFast)) && ((_e4086 & kFlagNormalMap) != 0u)) && ((_e4091 & kFlagBillboard) == 0u)) && ((_e4096 & 12u) != 0u)) && ((_e4104 & kFlagRoadModulate) == 0u)) {
                                                    {
                                                        let _e4109 = flags;
                                                        let _e4116 = flags;
                                                        explicit_norm_b = (((_e4109 & 1081344u) == 0u) && ((_e4116 & kFlagWaterNormalB) != 0u));
                                                        let _e4122 = explicit_norm_b;
                                                        if _e4122 {
                                                            {
                                                                spec_slot_is_norm_b = true;
                                                            }
                                                        } else {
                                                            let _e4124 = flags;
                                                            if ((_e4124 & kFlagSpecMap) != 0u) {
                                                                {
                                                                    let _e4131 = textureSampleLevel(spec_map_tex, spec_map_smp, vec2(0.5f), 10f);
                                                                    sp_avg = _e4131;
                                                                    let _e4133 = sp_avg;
                                                                    let _e4137 = sp_avg;
                                                                    let _e4142 = sp_avg;
                                                                    let _e4150 = sp_avg;
                                                                    if ((((_e4133.z < 0.001f) && (_e4137.w > 0.995f)) && (abs((_e4142.x - 0.5f)) < 0.2f)) && (abs((_e4150.y - 0.5f)) < 0.2f)) {
                                                                        {
                                                                            spec_slot_is_norm_b = true;
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e4160 = flags;
                                                let _e4165 = flags;
                                                let _e4170 = draw;
                                                if (((!(kEnvProbe) && ((_e4160 & kFlagNormalMap) != 0u)) && ((_e4165 & kFlagBillboard) == 0u)) && (_e4170.params.z < 0.5f)) {
                                                    {
                                                        if kMobileFast {
                                                            let _e4176 = flags;
                                                            if ((_e4176 & kFlagRoad) != 0u) {
                                                                local_63 = 24f;
                                                            } else {
                                                                local_63 = 22f;
                                                            }
                                                            let _e4183 = local_63;
                                                            local_65 = _e4183;
                                                        } else {
                                                            let _e4184 = flags;
                                                            if ((_e4184 & kFlagRoad) != 0u) {
                                                                local_64 = 95f;
                                                            } else {
                                                                local_64 = 75f;
                                                            }
                                                            let _e4191 = local_64;
                                                            local_65 = _e4191;
                                                        }
                                                        let _e4193 = local_65;
                                                        nm_near = _e4193;
                                                        if kMobileFast {
                                                            let _e4195 = flags;
                                                            if ((_e4195 & kFlagRoad) != 0u) {
                                                                local_66 = 44f;
                                                            } else {
                                                                local_66 = 40f;
                                                            }
                                                            let _e4202 = local_66;
                                                            local_68 = _e4202;
                                                        } else {
                                                            let _e4203 = flags;
                                                            if ((_e4203 & kFlagRoad) != 0u) {
                                                                local_67 = 165f;
                                                            } else {
                                                                local_67 = 130f;
                                                            }
                                                            let _e4210 = local_67;
                                                            local_68 = _e4210;
                                                        }
                                                        let _e4212 = local_68;
                                                        nm_far = _e4212;
                                                        let _e4215 = nm_near;
                                                        let _e4216 = nm_far;
                                                        let _e4217 = eye_dist;
                                                        fade_nm = (1f - smoothstep(_e4215, _e4216, _e4217));
                                                        let _e4221 = fade_nm;
                                                        if (_e4221 > 0.001f) {
                                                            {
                                                                let _e4229 = frame;
                                                                hex_global_nm = (((kEnableHexTiling && (kWorldPassMode != 2i)) && !(kMobileFast)) && (_e4229.shadow_bias.z > 0.5f));
                                                                let _e4236 = v_uv0_1;
                                                                let _e4237 = draw;
                                                                nm_uv = (_e4236 * _e4237.tint.xy);
                                                                let _e4242 = dp1_quad;
                                                                nm_dp1_ = _e4242;
                                                                let _e4244 = dp2_quad;
                                                                nm_dp2_ = _e4244;
                                                                let _e4246 = uv0_dx_quad;
                                                                let _e4247 = draw;
                                                                nm_dx = (_e4246 * _e4247.tint.xy);
                                                                let _e4252 = uv0_dy_quad;
                                                                let _e4253 = draw;
                                                                nm_dy = (_e4252 * _e4253.tint.xy);
                                                                let _e4259 = hex_global_nm;
                                                                if _e4259 {
                                                                    {
                                                                        let _e4260 = use_hex;
                                                                        if _e4260 {
                                                                            {
                                                                                loop {
                                                                                    {
                                                                                        let _e4261 = hex_a;
                                                                                        let _e4263 = hex_a;
                                                                                        let _e4265 = hex_a;
                                                                                        let _e4267 = nm_dx;
                                                                                        let _e4268 = hex_rot_v(_e4265.cs1_, _e4267);
                                                                                        let _e4269 = hex_a;
                                                                                        let _e4271 = nm_dy;
                                                                                        let _e4272 = hex_rot_v(_e4269.cs1_, _e4271);
                                                                                        let _e4273 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4263.uv1_, _e4268, _e4272);
                                                                                        let _e4280 = hex_rot_t(_e4261.cs1_, ((_e4273.xy * 2f) - vec2(1f)));
                                                                                        _n1_ = _e4280;
                                                                                        let _e4282 = hex_a;
                                                                                        let _e4284 = hex_a;
                                                                                        let _e4286 = hex_a;
                                                                                        let _e4288 = nm_dx;
                                                                                        let _e4289 = hex_rot_v(_e4286.cs2_, _e4288);
                                                                                        let _e4290 = hex_a;
                                                                                        let _e4292 = nm_dy;
                                                                                        let _e4293 = hex_rot_v(_e4290.cs2_, _e4292);
                                                                                        let _e4294 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4284.uv2_, _e4289, _e4293);
                                                                                        let _e4301 = hex_rot_t(_e4282.cs2_, ((_e4294.xy * 2f) - vec2(1f)));
                                                                                        _n2_ = _e4301;
                                                                                        let _e4303 = hex_a;
                                                                                        let _e4305 = hex_a;
                                                                                        let _e4307 = hex_a;
                                                                                        let _e4309 = nm_dx;
                                                                                        let _e4310 = hex_rot_v(_e4307.cs3_, _e4309);
                                                                                        let _e4311 = hex_a;
                                                                                        let _e4313 = nm_dy;
                                                                                        let _e4314 = hex_rot_v(_e4311.cs3_, _e4313);
                                                                                        let _e4315 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4305.uv3_, _e4310, _e4314);
                                                                                        let _e4322 = hex_rot_t(_e4303.cs3_, ((_e4315.xy * 2f) - vec2(1f)));
                                                                                        _n3_ = _e4322;
                                                                                        let _e4324 = _n1_;
                                                                                        let _e4325 = hex_w_a;
                                                                                        let _e4328 = _n2_;
                                                                                        let _e4329 = hex_w_a;
                                                                                        let _e4333 = _n3_;
                                                                                        let _e4334 = hex_w_a;
                                                                                        nm_dxy = (((_e4324 * _e4325.x) + (_e4328 * _e4329.y)) + (_e4333 * _e4334.z));
                                                                                    }
                                                                                    if true {
                                                                                        break;
                                                                                    }
                                                                                }
                                                                                let _e4340 = hex_blend;
                                                                                if (_e4340 < 0.999f) {
                                                                                    {
                                                                                        let _e4343 = nm_uv;
                                                                                        let _e4344 = nm_dx;
                                                                                        let _e4345 = nm_dy;
                                                                                        let _e4346 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4343, _e4344, _e4345);
                                                                                        let _e4353 = nm_dxy;
                                                                                        let _e4354 = hex_blend;
                                                                                        nm_dxy = mix(((_e4346.xy * 2f) - vec2(1f)), _e4353, vec2(_e4354));
                                                                                    }
                                                                                }
                                                                            }
                                                                        } else {
                                                                            {
                                                                                let _e4357 = nm_uv;
                                                                                let _e4358 = nm_dx;
                                                                                let _e4359 = nm_dy;
                                                                                let _e4360 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4357, _e4358, _e4359);
                                                                                nm_dxy = ((_e4360.xy * 2f) - vec2(1f));
                                                                            }
                                                                        }
                                                                    }
                                                                } else {
                                                                    {
                                                                        let _e4367 = nm_uv;
                                                                        let _e4368 = nm_dx;
                                                                        let _e4369 = nm_dy;
                                                                        let _e4370 = textureSampleGrad(normal_map_tex, normal_map_smp, _e4367, _e4368, _e4369);
                                                                        nm_dxy = ((_e4370.xy * 2f) - vec2(1f));
                                                                    }
                                                                }
                                                                let _e4377 = n_geom;
                                                                let _e4378 = nm_dp1_;
                                                                let _e4379 = nm_dp2_;
                                                                let _e4380 = nm_dx;
                                                                let _e4381 = nm_dy;
                                                                let _e4382 = nm_dxy;
                                                                let _e4383 = perturb_normal_dxy_dp_duv(_e4377, _e4378, _e4379, _e4380, _e4381, _e4382);
                                                                np = _e4383;
                                                                let _e4387 = spec_slot_is_norm_b;
                                                                let _e4388 = layer_b_w;
                                                                if (_e4387 && (_e4388 > 0.01f)) {
                                                                    {
                                                                        let _e4392 = uv0_dx_quad;
                                                                        let _e4393 = draw;
                                                                        sb_dx = (_e4392 * _e4393.tint.zw);
                                                                        let _e4398 = uv0_dy_quad;
                                                                        let _e4399 = draw;
                                                                        sb_dy = (_e4398 * _e4399.tint.zw);
                                                                        let _e4405 = hex_global_nm;
                                                                        let _e4406 = use_hex;
                                                                        if (_e4405 && _e4406) {
                                                                            {
                                                                                loop {
                                                                                    {
                                                                                        let _e4408 = hex_b;
                                                                                        let _e4410 = hex_b;
                                                                                        let _e4412 = hex_b;
                                                                                        let _e4414 = sb_dx;
                                                                                        let _e4415 = hex_rot_v(_e4412.cs1_, _e4414);
                                                                                        let _e4416 = hex_b;
                                                                                        let _e4418 = sb_dy;
                                                                                        let _e4419 = hex_rot_v(_e4416.cs1_, _e4418);
                                                                                        let _e4420 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4410.uv1_, _e4415, _e4419);
                                                                                        let _e4427 = hex_rot_t(_e4408.cs1_, ((_e4420.xy * 2f) - vec2(1f)));
                                                                                        _n1_1 = _e4427;
                                                                                        let _e4429 = hex_b;
                                                                                        let _e4431 = hex_b;
                                                                                        let _e4433 = hex_b;
                                                                                        let _e4435 = sb_dx;
                                                                                        let _e4436 = hex_rot_v(_e4433.cs2_, _e4435);
                                                                                        let _e4437 = hex_b;
                                                                                        let _e4439 = sb_dy;
                                                                                        let _e4440 = hex_rot_v(_e4437.cs2_, _e4439);
                                                                                        let _e4441 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4431.uv2_, _e4436, _e4440);
                                                                                        let _e4448 = hex_rot_t(_e4429.cs2_, ((_e4441.xy * 2f) - vec2(1f)));
                                                                                        _n2_1 = _e4448;
                                                                                        let _e4450 = hex_b;
                                                                                        let _e4452 = hex_b;
                                                                                        let _e4454 = hex_b;
                                                                                        let _e4456 = sb_dx;
                                                                                        let _e4457 = hex_rot_v(_e4454.cs3_, _e4456);
                                                                                        let _e4458 = hex_b;
                                                                                        let _e4460 = sb_dy;
                                                                                        let _e4461 = hex_rot_v(_e4458.cs3_, _e4460);
                                                                                        let _e4462 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4452.uv3_, _e4457, _e4461);
                                                                                        let _e4469 = hex_rot_t(_e4450.cs3_, ((_e4462.xy * 2f) - vec2(1f)));
                                                                                        _n3_1 = _e4469;
                                                                                        let _e4471 = _n1_1;
                                                                                        let _e4472 = hex_w_b;
                                                                                        let _e4475 = _n2_1;
                                                                                        let _e4476 = hex_w_b;
                                                                                        let _e4480 = _n3_1;
                                                                                        let _e4481 = hex_w_b;
                                                                                        nm_b_dxy = (((_e4471 * _e4472.x) + (_e4475 * _e4476.y)) + (_e4480 * _e4481.z));
                                                                                    }
                                                                                    if true {
                                                                                        break;
                                                                                    }
                                                                                }
                                                                                let _e4487 = hex_blend;
                                                                                if (_e4487 < 0.999f) {
                                                                                    {
                                                                                        let _e4490 = uv_b_saved;
                                                                                        let _e4491 = sb_dx;
                                                                                        let _e4492 = sb_dy;
                                                                                        let _e4493 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4490, _e4491, _e4492);
                                                                                        let _e4500 = nm_b_dxy;
                                                                                        let _e4501 = hex_blend;
                                                                                        nm_b_dxy = mix(((_e4493.xy * 2f) - vec2(1f)), _e4500, vec2(_e4501));
                                                                                    }
                                                                                }
                                                                            }
                                                                        } else {
                                                                            {
                                                                                let _e4504 = uv_b_saved;
                                                                                let _e4505 = sb_dx;
                                                                                let _e4506 = sb_dy;
                                                                                let _e4507 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4504, _e4505, _e4506);
                                                                                nm_b_dxy = ((_e4507.xy * 2f) - vec2(1f));
                                                                            }
                                                                        }
                                                                        let _e4514 = n_geom;
                                                                        let _e4515 = dp1_quad;
                                                                        let _e4516 = dp2_quad;
                                                                        let _e4517 = sb_dx;
                                                                        let _e4518 = sb_dy;
                                                                        let _e4519 = nm_b_dxy;
                                                                        let _e4520 = perturb_normal_dxy_dp_duv(_e4514, _e4515, _e4516, _e4517, _e4518, _e4519);
                                                                        np_b = _e4520;
                                                                        let _e4522 = np;
                                                                        np_h0_ = _e4522;
                                                                        let _e4524 = np_b;
                                                                        np_h1_ = _e4524;
                                                                        let _e4526 = np_h0_;
                                                                        let _e4527 = np_h1_;
                                                                        let _e4528 = layer_b_w;
                                                                        np_m = mix(_e4526, _e4527, vec3(_e4528));
                                                                        let _e4532 = np_m;
                                                                        let _e4533 = np_m;
                                                                        np_l2_ = dot(_e4532, _e4533);
                                                                        let _e4536 = np_l2_;
                                                                        if (_e4536 > 0.000001f) {
                                                                            let _e4539 = np_m;
                                                                            let _e4540 = np_l2_;
                                                                            local_69 = vec3<f32>((_e4539 * inverseSqrt(_e4540)));
                                                                        } else {
                                                                            let _e4544 = n_geom;
                                                                            local_69 = _e4544;
                                                                        }
                                                                        let _e4546 = local_69;
                                                                        np = _e4546;
                                                                    }
                                                                }
                                                                let _e4547 = spec_slot_is_norm_b;
                                                                let _e4549 = flags;
                                                                let _e4554 = layer_b_w;
                                                                let _e4557 = layer_c_w;
                                                                if ((!(_e4547) && ((_e4549 & kFlagRoad) != 0u)) && ((_e4554 > 0.01f) || (_e4557 > 0.01f))) {
                                                                    {
                                                                        let _e4562 = nm_strength;
                                                                        let _e4565 = layer_b_w;
                                                                        let _e4569 = layer_c_w;
                                                                        nm_strength = (_e4562 * (mix(1f, 0.58f, _e4565) * mix(1f, 0.45f, _e4569)));
                                                                    }
                                                                }
                                                                let _e4573 = n_geom;
                                                                n_h0_ = _e4573;
                                                                let _e4575 = np;
                                                                n_h1_ = _e4575;
                                                                let _e4577 = n_h0_;
                                                                let _e4578 = n_h1_;
                                                                let _e4579 = fade_nm;
                                                                let _e4580 = nm_strength;
                                                                n_m = mix(_e4577, _e4578, vec3((_e4579 * _e4580)));
                                                                let _e4585 = n_m;
                                                                let _e4586 = n_m;
                                                                n_l2_ = dot(_e4585, _e4586);
                                                                let _e4589 = n_l2_;
                                                                if (_e4589 > 0.000001f) {
                                                                    let _e4592 = n_m;
                                                                    let _e4593 = n_l2_;
                                                                    local_70 = vec3<f32>((_e4592 * inverseSqrt(_e4593)));
                                                                } else {
                                                                    let _e4597 = n_geom;
                                                                    local_70 = _e4597;
                                                                }
                                                                let _e4599 = local_70;
                                                                n_16 = _e4599;
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e4603 = flags;
                                                let _e4608 = spec_slot_is_norm_b;
                                                let _e4611 = flags;
                                                let _e4616 = flags;
                                                let _e4624 = flags;
                                                has_real_spec = ((((!(kEnvProbe) && ((_e4603 & kFlagSpecMap) != 0u)) && !(_e4608)) && ((_e4611 & kFlagBillboard) == 0u)) && !(((kMobileFast && ((_e4616 & 12u) != 0u)) && ((_e4624 & kFlagNormalMap) != 0u))));
                                                let _e4632 = has_real_spec;
                                                if _e4632 {
                                                    {
                                                        let _e4633 = v_uv0_1;
                                                        let _e4634 = draw;
                                                        sp_uv = (_e4633 * _e4634.tint.xy);
                                                        let _e4639 = uv0_dx_quad;
                                                        let _e4640 = draw;
                                                        sp_dx = (_e4639 * _e4640.tint.xy);
                                                        let _e4645 = uv0_dy_quad;
                                                        let _e4646 = draw;
                                                        sp_dy = (_e4645 * _e4646.tint.xy);
                                                        let _e4654 = frame;
                                                        let _e4660 = use_hex;
                                                        if (((kEnableHexTiling && !(kMobileFast)) && (_e4654.shadow_bias.z > 0.5f)) && _e4660) {
                                                            {
                                                                loop {
                                                                    {
                                                                        let _e4662 = hex_a;
                                                                        let _e4664 = hex_a;
                                                                        let _e4666 = sp_dx;
                                                                        let _e4667 = hex_rot_v(_e4664.cs1_, _e4666);
                                                                        let _e4668 = hex_a;
                                                                        let _e4670 = sp_dy;
                                                                        let _e4671 = hex_rot_v(_e4668.cs1_, _e4670);
                                                                        let _e4672 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4662.uv1_, _e4667, _e4671);
                                                                        _s1_ = _e4672;
                                                                        let _e4674 = hex_a;
                                                                        let _e4676 = hex_a;
                                                                        let _e4678 = sp_dx;
                                                                        let _e4679 = hex_rot_v(_e4676.cs2_, _e4678);
                                                                        let _e4680 = hex_a;
                                                                        let _e4682 = sp_dy;
                                                                        let _e4683 = hex_rot_v(_e4680.cs2_, _e4682);
                                                                        let _e4684 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4674.uv2_, _e4679, _e4683);
                                                                        _s2_ = _e4684;
                                                                        let _e4686 = hex_a;
                                                                        let _e4688 = hex_a;
                                                                        let _e4690 = sp_dx;
                                                                        let _e4691 = hex_rot_v(_e4688.cs3_, _e4690);
                                                                        let _e4692 = hex_a;
                                                                        let _e4694 = sp_dy;
                                                                        let _e4695 = hex_rot_v(_e4692.cs3_, _e4694);
                                                                        let _e4696 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4686.uv3_, _e4691, _e4695);
                                                                        _s3_ = _e4696;
                                                                        let _e4698 = _s1_;
                                                                        let _e4699 = hex_w_a;
                                                                        let _e4702 = _s2_;
                                                                        let _e4703 = hex_w_a;
                                                                        let _e4707 = _s3_;
                                                                        let _e4708 = hex_w_a;
                                                                        sp_sample = (((_e4698 * _e4699.x) + (_e4702 * _e4703.y)) + (_e4707 * _e4708.z));
                                                                    }
                                                                    if true {
                                                                        break;
                                                                    }
                                                                }
                                                                let _e4714 = hex_blend;
                                                                if (_e4714 < 0.999f) {
                                                                    {
                                                                        let _e4717 = sp_uv;
                                                                        let _e4718 = sp_dx;
                                                                        let _e4719 = sp_dy;
                                                                        let _e4720 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4717, _e4718, _e4719);
                                                                        let _e4721 = sp_sample;
                                                                        let _e4722 = hex_blend;
                                                                        sp_sample = mix(_e4720, _e4721, vec4(_e4722));
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e4725 = sp_uv;
                                                                let _e4726 = sp_dx;
                                                                let _e4727 = sp_dy;
                                                                let _e4728 = textureSampleGrad(spec_map_tex, spec_map_smp, _e4725, _e4726, _e4727);
                                                                sp_sample = _e4728;
                                                            }
                                                        }
                                                        let _e4729 = sp_sample;
                                                        spec_mask = dot(_e4729.xyz, vec3(0.3333f));
                                                    }
                                                }
                                                let _e4740 = flags;
                                                if ((_e4740 & 1097776u) == 0u) {
                                                    {
                                                        let _e4753 = draw;
                                                        lmp = unpack2x16float(bitcast<u32>(_e4753.params.w));
                                                        let _e4759 = lmp;
                                                        let _e4764 = lmp;
                                                        if ((_e4759.y < -0.01f) && (_e4764.y >= -4.5f)) {
                                                            {
                                                                let _e4770 = lmp;
                                                                refl_strength = -(_e4770.y);
                                                                let _e4773 = flags;
                                                                let _e4777 = lmp;
                                                                let _e4782 = lmp;
                                                                if ((((_e4773 & kFlagLightMap) != 0u) && (_e4777.x > 0.01f)) && (_e4782.x <= 6f)) {
                                                                    let _e4787 = lmp;
                                                                    lm_scale = _e4787.x;
                                                                }
                                                            }
                                                        } else {
                                                            let _e4789 = flags;
                                                            let _e4793 = lmp;
                                                            let _e4798 = lmp;
                                                            if ((((_e4789 & kFlagLightMap) != 0u) && (_e4793.x > 0.01f)) && (_e4798.x <= 6f)) {
                                                                {
                                                                    let _e4803 = lmp;
                                                                    lm_scale = _e4803.x;
                                                                    let _e4805 = lmp;
                                                                    let _e4809 = lmp;
                                                                    if ((_e4805.y >= 0f) && (_e4809.y <= 0.5f)) {
                                                                        let _e4814 = lmp;
                                                                        ao_floor = _e4814.y;
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e4818 = flags;
                                                let _e4822 = flags;
                                                if (((_e4818 & kFlagAoMap) != 0u) && ((_e4822 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e4827 = ao_floor;
                                                        let _e4829 = ao_floor;
                                                        let _e4831 = v_uv2_1;
                                                        let _e4832 = textureSample(ao_map_tex, ao_map_smp, _e4831);
                                                        ao = (_e4827 + ((1f - _e4829) * _e4832.y));
                                                    }
                                                }
                                                let _e4836 = n_16;
                                                let _e4837 = sun_8;
                                                ndl = max(dot(_e4836, _e4837), 0f);
                                                let _e4844 = flags;
                                                is_bb_shadow = ((_e4844 & kFlagBillboard) != 0u);
                                                let _e4849 = flags;
                                                let _e4853 = flags;
                                                is_flag_cloth = (((_e4849 & kFlagAnimFlag) != 0u) && ((_e4853 & kFlagGrass) == 0u));
                                                let _e4859 = is_bb_shadow;
                                                let _e4860 = flags;
                                                is_fol_soft = (_e4859 || ((_e4860 & kFlagAnimFlag) != 0u));
                                                let _e4866 = shadow_scale;
                                                let _e4869 = is_bb_shadow;
                                                let _e4870 = ndl;
                                                let _e4877 = eye_dist;
                                                if (((_e4866 > 0.001f) && (_e4869 || (_e4870 > 0f))) && ((!(kMobileFast) || kThreeCascades) || (_e4877 < 420f))) {
                                                    {
                                                        let _e4882 = is_flag_cloth;
                                                        if _e4882 {
                                                            let _e4883 = v_position_1;
                                                            let _e4884 = up_10;
                                                            let _e4888 = sun_8;
                                                            local_71 = ((_e4883 + (_e4884 * 0.35f)) + (_e4888 * 0.25f));
                                                        } else {
                                                            let _e4892 = v_position_1;
                                                            local_71 = _e4892;
                                                        }
                                                        let _e4894 = local_71;
                                                        sh_pos = _e4894;
                                                        let _e4896 = sh_pos;
                                                        let _e4897 = is_bb_shadow;
                                                        let _e4898 = is_flag_cloth;
                                                        if (_e4897 || _e4898) {
                                                            let _e4900 = up_10;
                                                            local_72 = _e4900;
                                                        } else {
                                                            let _e4901 = n_geom;
                                                            local_72 = _e4901;
                                                        }
                                                        let _e4903 = local_72;
                                                        let _e4904 = is_bb_shadow;
                                                        let _e4906 = is_flag_cloth;
                                                        let _e4909 = blend_2;
                                                        let _e4914 = blend_2;
                                                        let _e4917 = is_bb_shadow;
                                                        let _e4919 = is_flag_cloth;
                                                        let _e4921 = eye_dist;
                                                        let _e4926 = sun_shadow(_e4896, _e4903, ((!(_e4904) && !(_e4906)) && (_e4909 != kCoverage)), (((((kWorldPassMode == 2i) || (_e4914 == kCoverage)) || _e4917) || _e4919) || (kMobileFast && (_e4921 > 24f))));
                                                        s_val = _e4926;
                                                        let _e4928 = is_flag_cloth;
                                                        if _e4928 {
                                                            let _e4931 = s_val;
                                                            local_74 = mix(0.62f, 1f, _e4931);
                                                        } else {
                                                            let _e4933 = is_fol_soft;
                                                            if _e4933 {
                                                                let _e4936 = s_val;
                                                                local_73 = mix(0.38f, 1f, _e4936);
                                                            } else {
                                                                let _e4938 = s_val;
                                                                local_73 = _e4938;
                                                            }
                                                            let _e4940 = local_73;
                                                            local_74 = _e4940;
                                                        }
                                                        let _e4942 = local_74;
                                                        raw_shade = _e4942;
                                                    }
                                                }
                                                let _e4944 = raw_shade;
                                                let _e4945 = shadow_scale;
                                                shade = mix(1f, _e4944, _e4945);
                                                let _e4948 = frame;
                                                if (_e4948.sun_color.w >= 0f) {
                                                    let _e4953 = frame;
                                                    local_75 = max(_e4953.car_light_top.w, 0.01f);
                                                } else {
                                                    local_75 = 1f;
                                                }
                                                let _e4960 = local_75;
                                                ibl_amb = _e4960;
                                                let _e4962 = flags;
                                                let _e4971 = flags;
                                                is_prop_pix = (((_e4962 & 896u) != 0u) && ((_e4971 & kFlagBillboard) == 0u));
                                                let _e4977 = is_fol_soft;
                                                let _e4978 = flags;
                                                let _e4983 = is_flag_cloth;
                                                is_veg_pix = ((_e4977 || ((_e4978 & kFlagGrass) != 0u)) && !(_e4983));
                                                let _e4987 = frame;
                                                if (_e4987.ground_color.w >= -0.5f) {
                                                    local_76 = 1f;
                                                } else {
                                                    local_76 = 0f;
                                                }
                                                let _e4996 = local_76;
                                                let _e5000 = up_10;
                                                let _e5001 = sun_8;
                                                let _e5006 = frame;
                                                day_bounce = ((_e4996 * smoothstep(-0.02f, 0.18f, dot(_e5000, _e5001))) * (1f - clamp(_e5006.sky_color.w, 0f, 1f)));
                                                let _e5015 = is_veg_pix;
                                                if _e5015 {
                                                    local_78 = 1.38f;
                                                } else {
                                                    let _e5017 = is_prop_pix;
                                                    if _e5017 {
                                                        local_77 = 1.28f;
                                                    } else {
                                                        local_77 = 1.22f;
                                                    }
                                                    let _e5021 = local_77;
                                                    local_78 = _e5021;
                                                }
                                                let _e5023 = local_78;
                                                amb_day_gain = _e5023;
                                                let _e5025 = is_prop_pix;
                                                let _e5026 = is_veg_pix;
                                                if (_e5025 || _e5026) {
                                                    let _e5029 = sky_col;
                                                    let _e5032 = gnd_col;
                                                    local_79 = ((0.72f * _e5029) + (0.28f * _e5032));
                                                } else {
                                                    let _e5035 = gnd_col;
                                                    let _e5036 = sky_col;
                                                    let _e5039 = n_16;
                                                    let _e5040 = up_10;
                                                    local_79 = mix(_e5035, _e5036, vec3((0.5f + (0.5f * dot(_e5039, _e5040)))));
                                                }
                                                let _e5047 = local_79;
                                                let _e5049 = amb_day_gain;
                                                let _e5050 = day_bounce;
                                                hemi_amb = (_e5047 * mix(1f, _e5049, _e5050));
                                                let _e5054 = draw;
                                                let _e5057 = draw;
                                                emissive_force = clamp(((_e5054.params.z - floor((_e5057.params.z + 0.01f))) / 0.45f), 0f, 1f);
                                                let _e5070 = flags;
                                                has_lm = ((_e5070 & kFlagLightMap) != 0u);
                                                let _e5075 = flags;
                                                has_em = ((_e5075 & kFlagEmissiveMap) != 0u);
                                                let _e5083 = has_lm;
                                                if _e5083 {
                                                    {
                                                        let _e5084 = frame;
                                                        let _e5087 = emissive_force;
                                                        lm_gain = max(_e5084.sky_color.w, _e5087);
                                                        let _e5090 = lm_gain;
                                                        if (_e5090 > 0.002f) {
                                                            {
                                                                let _e5093 = v_uv2_1;
                                                                let _e5094 = sample_light_map_clamp(_e5093);
                                                                let _e5096 = lm_gain;
                                                                let _e5097 = lm_scale;
                                                                lm_irrad = (_e5094.xyz * (_e5096 * _e5097));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e5100 = blend_2;
                                                let _e5102 = flags;
                                                let _e5112 = flags;
                                                is_terrain_or_road = (((_e5100 == kOpaque) && ((_e5102 & 1048588u) != 0u)) && ((_e5112 & 229424u) == 0u));
                                                let _e5127 = is_terrain_or_road;
                                                let _e5128 = v_colour_1;
                                                if (_e5127 && (_e5128.w < 0.995f)) {
                                                    let _e5133 = v_colour_1;
                                                    let _e5135 = v_colour_1;
                                                    local_80 = (_e5133.w * _e5135.w);
                                                } else {
                                                    local_80 = 1f;
                                                }
                                                let _e5140 = local_80;
                                                vcol_a_dark = _e5140;
                                                let _e5142 = t_1;
                                                let _e5144 = vcol_a_dark;
                                                albedo_shaded = (_e5142.xyz * _e5144);
                                                let _e5147 = is_prop_pix;
                                                let _e5149 = is_fol_soft;
                                                let _e5152 = shadow_scale;
                                                if ((!(_e5147) && !(_e5149)) && (_e5152 > 0.001f)) {
                                                    let _e5157 = shade;
                                                    let _e5159 = shadow_scale;
                                                    let _e5161 = shadow_ambient_tint(((1f - _e5157) * _e5159));
                                                    local_81 = _e5161;
                                                } else {
                                                    local_81 = vec3(1f);
                                                }
                                                let _e5165 = local_81;
                                                sh_amb_mod = _e5165;
                                                let _e5167 = is_veg_pix;
                                                if _e5167 {
                                                    let _e5168 = ndl;
                                                    let _e5169 = n_16;
                                                    let _e5170 = sun_8;
                                                    local_82 = mix(_e5168, clamp(((dot(_e5169, _e5170) * 0.55f) + 0.45f), 0f, 1f), 0.65f);
                                                } else {
                                                    let _e5181 = ndl;
                                                    local_82 = _e5181;
                                                }
                                                let _e5183 = local_82;
                                                ndl_eff = _e5183;
                                                let _e5185 = sun_col;
                                                let _e5188 = day_bounce;
                                                let _e5191 = ndl_eff;
                                                let _e5193 = shade;
                                                let _e5195 = hemi_amb;
                                                let _e5196 = sh_amb_mod;
                                                let _e5199 = ao;
                                                let _e5201 = lm_irrad;
                                                light = ((((((_e5185 * mix(1f, 1.18f, _e5188)) * _e5191) * _e5193) + (_e5195 * _e5196)) * _e5199) + _e5201);
                                                let _e5204 = albedo_shaded;
                                                let _e5205 = light;
                                                let _e5207 = draw;
                                                colour_4 = ((_e5204 * _e5205) * _e5207.up.w);
                                                let _e5212 = flags;
                                                is_tree_foliage = ((_e5212 & 393216u) == 393216u);
                                                let _e5222 = flags;
                                                let _e5229 = is_tree_foliage;
                                                is_foliage_sss = (((_e5222 & 262176u) != 0u) || _e5229);
                                                let _e5232 = is_foliage_sss;
                                                if _e5232 {
                                                    {
                                                        let _e5233 = up_10;
                                                        let _e5234 = sun_8;
                                                        sun_elev_fol = clamp(dot(_e5233, _e5234), 0f, 1f);
                                                        let _e5242 = sun_elev_fol;
                                                        sss_vis = smoothstep(0.02f, 0.22f, _e5242);
                                                        let _e5245 = sss_vis;
                                                        if (_e5245 > 0.001f) {
                                                            {
                                                                let _e5248 = view;
                                                                let _e5249 = sun_8;
                                                                bs_d = clamp(dot(_e5248, -(_e5249)), 0f, 1f);
                                                                let _e5256 = bs_d;
                                                                back_scatter = pow(_e5256, 1.8f);
                                                                let _e5260 = n_16;
                                                                let _e5262 = sun_8;
                                                                rim_wrap = clamp(((dot(-(_e5260), _e5262) * 0.5f) + 0.5f), 0f, 1f);
                                                                let _e5272 = flags;
                                                                if ((_e5272 & kFlagBillboard) != 0u) {
                                                                    local_83 = 0.92f;
                                                                } else {
                                                                    local_83 = 1.02f;
                                                                }
                                                                let _e5279 = local_83;
                                                                let _e5280 = sss_vis;
                                                                sss_gain = (_e5279 * _e5280);
                                                                let _e5283 = t_1;
                                                                let _e5290 = sun_col;
                                                                let _e5292 = back_scatter;
                                                                let _e5295 = rim_wrap;
                                                                let _e5302 = shade;
                                                                let _e5305 = sss_gain;
                                                                let _e5307 = ao;
                                                                fol_sss = ((((((_e5283.xyz * vec3<f32>(1.28f, 1.1f, 0.76f)) * _e5290) * ((_e5292 * 0.58f) + (_e5295 * 0.42f))) * mix(0.6f, 1f, _e5302)) * _e5305) * _e5307);
                                                                let _e5310 = colour_4;
                                                                let _e5311 = fol_sss;
                                                                let _e5312 = draw;
                                                                colour_4 = (_e5310 + (_e5311 * _e5312.up.w));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e5325 = flags;
                                                let _e5330 = flags;
                                                is_road_pix = (((kWorldPassMode != 2i) && ((_e5325 & kFlagRoad) != 0u)) && ((_e5330 & kFlagBillboard) == 0u));
                                                let _e5336 = is_road_pix;
                                                if _e5336 {
                                                    {
                                                        let _e5338 = t_1;
                                                        inv_b = (1f / max(_e5338.z, 0.02f));
                                                        let _e5344 = t_1;
                                                        let _e5346 = inv_b;
                                                        rb_ratio = (_e5344.x * _e5346);
                                                        let _e5349 = t_1;
                                                        let _e5351 = inv_b;
                                                        gb_ratio = (_e5349.y * _e5351);
                                                        let _e5354 = t_1;
                                                        let _e5356 = t_1;
                                                        rg_ratio = (_e5354.x / max(_e5356.y, 0.02f));
                                                        let _e5364 = rb_ratio;
                                                        let _e5368 = gb_ratio;
                                                        let _e5374 = rg_ratio;
                                                        ochre_mask = ((smoothstep(1.3f, 1.85f, _e5364) * smoothstep(1.1f, 1.42f, _e5368)) * (1f - smoothstep(1.75f, 2.35f, _e5374)));
                                                        let _e5379 = has_real_spec;
                                                        if _e5379 {
                                                            let _e5380 = ochre_mask;
                                                            local_84 = (_e5380 * 0.78f);
                                                        } else {
                                                            let _e5383 = ochre_mask;
                                                            local_84 = _e5383;
                                                        }
                                                        let _e5385 = local_84;
                                                        dirt_road = _e5385;
                                                        let _e5389 = dirt_road;
                                                        road_asphalt_w = (1f - (0.86f * _e5389));
                                                        let _e5395 = layer_b_w;
                                                        let _e5399 = layer_c_w;
                                                        let _e5402 = road_asphalt_w;
                                                        road_layer_spec = ((mix(1f, 0.4f, _e5395) * mix(1f, 0.26f, _e5399)) * _e5402);
                                                        let _e5406 = layer_b_w;
                                                        let _e5410 = layer_c_w;
                                                        let _e5415 = dirt_road;
                                                        road_layer_gloss = ((mix(1f, 0.34f, _e5406) * mix(1f, 0.22f, _e5410)) * mix(1f, 0.25f, _e5415));
                                                        if kEnableSsr {
                                                            let _e5420 = spec_mask;
                                                            let _e5423 = road_spec_mod;
                                                            let _e5425 = road_layer_spec;
                                                            surf_gloss = clamp((((0.18f + (0.24f * _e5420)) * _e5423) * _e5425), 0.02f, 0.44f);
                                                        }
                                                        let _e5433 = up_10;
                                                        let _e5434 = sun_8;
                                                        let _e5438 = frame;
                                                        road_day = (smoothstep(-0.04f, 0.16f, dot(_e5433, _e5434)) * (1f - clamp(_e5438.sky_color.w, 0f, 1f)));
                                                        let _e5447 = road_day;
                                                        if (_e5447 > 0.001f) {
                                                            {
                                                                let _e5450 = n_16;
                                                                let _e5451 = view;
                                                                nv_road = clamp(dot(_e5450, _e5451), 0f, 1f);
                                                                let _e5457 = view;
                                                                let _e5459 = n_16;
                                                                road_refl_dir = reflect(-(_e5457), _e5459);
                                                                let _e5462 = road_refl_dir;
                                                                let _e5463 = sun_8;
                                                                rs_dot = max(dot(_e5462, _e5463), 0f);
                                                                let _e5468 = rs_dot;
                                                                let _e5469 = rs_dot;
                                                                rs2_ = (_e5468 * _e5469);
                                                                if kMobileFast {
                                                                    let _e5472 = rs2_;
                                                                    let _e5473 = rs2_;
                                                                    local_85 = (_e5472 * _e5473);
                                                                } else {
                                                                    let _e5475 = rs_dot;
                                                                    local_85 = pow(_e5475, 4.5f);
                                                                }
                                                                let _e5479 = local_85;
                                                                road_sun_align = _e5479;
                                                                let _e5481 = gnd_col;
                                                                let _e5482 = sky_col;
                                                                let _e5486 = ibl_amb;
                                                                let _e5490 = frame;
                                                                let _e5496 = frame;
                                                                let _e5501 = sun_col;
                                                                let _e5505 = road_sun_align;
                                                                road_env_col = mix((((mix(_e5481, _e5482, vec3(0.58f)) * _e5486) * 1.05f) + (_e5490.fog_color.xyz * 0.2f)), max((_e5496.fog_scatter.xyz * 1.35f), (_e5501 * 0.85f)), vec3(_e5505));
                                                                let _e5510 = nv_road;
                                                                omv_rd = (1f - _e5510);
                                                                let _e5513 = omv_rd;
                                                                let _e5514 = omv_rd;
                                                                omv_rd2_ = (_e5513 * _e5514);
                                                                let _e5519 = omv_rd2_;
                                                                let _e5520 = omv_rd2_;
                                                                let _e5524 = road_layer_spec;
                                                                let _e5526 = road_spec_mod;
                                                                let _e5530 = shade;
                                                                let _e5533 = ao;
                                                                let _e5535 = road_day;
                                                                road_env_fres = ((((((0.02f + (0.13f * (_e5519 * _e5520))) * _e5524) * _e5526) * mix(0.2f, 1f, _e5530)) * _e5533) * _e5535);
                                                                let _e5538 = colour_4;
                                                                let _e5539 = road_env_col;
                                                                let _e5540 = road_env_fres;
                                                                let _e5542 = draw;
                                                                colour_4 = (_e5538 + ((_e5539 * _e5540) * _e5542.up.w));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e5551 = refl_strength;
                                                let _e5555 = flags;
                                                if (((kWorldPassMode != 2i) && (_e5551 > 0.01f)) && ((_e5555 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e5562 = spec_mask;
                                                        refl_mask = mix(0.75f, 1f, sqrt(clamp(_e5562, 0f, 1f)));
                                                        let _e5568 = is_road_pix;
                                                        if (kEnableSsr && !(_e5568)) {
                                                            let _e5573 = refl_mask;
                                                            surf_gloss = clamp((0.32f + (0.36f * _e5573)), 0.3f, 0.68f);
                                                        }
                                                        let _e5579 = n_16;
                                                        let _e5580 = view;
                                                        nv_r = clamp(dot(_e5579, _e5580), 0f, 1f);
                                                        let _e5586 = view;
                                                        let _e5588 = n_16;
                                                        r_dir_1 = reflect(-(_e5586), _e5588);
                                                        let _e5591 = r_dir_1;
                                                        let _e5592 = up_10;
                                                        r_up_1 = dot(_e5591, _e5592);
                                                        let _e5595 = r_up_1;
                                                        if (_e5595 < 0.04f) {
                                                            let _e5598 = r_dir_1;
                                                            let _e5599 = up_10;
                                                            let _e5601 = r_up_1;
                                                            r_dir_1 = normalize((_e5598 + (_e5599 * (0.04f - _e5601))));
                                                        }
                                                        let _e5608 = refl_strength;
                                                        refl_mip = mix(2.5f, 1.2f, clamp((_e5608 * 0.45f), 0f, 1f));
                                                        let _e5616 = frame;
                                                        if (_e5616.shadow_far_bias.z > 0.5f) {
                                                            let _e5621 = r_dir_1;
                                                            let _e5622 = render_to_game_dir(_e5621);
                                                            let _e5623 = refl_mip;
                                                            let _e5624 = textureSampleLevel(environment_tex, environment_smp, _e5622, _e5623);
                                                            let _e5627 = sanitize_hdr(_e5624.xyz, 32f);
                                                            local_86 = _e5627;
                                                        } else {
                                                            let _e5628 = gnd_col;
                                                            let _e5629 = sky_col;
                                                            let _e5633 = r_dir_1;
                                                            let _e5634 = up_10;
                                                            let _e5639 = ibl_amb;
                                                            local_86 = (mix(_e5628, _e5629, vec3(smoothstep(-0.08f, 0.35f, dot(_e5633, _e5634)))) * _e5639);
                                                        }
                                                        let _e5642 = local_86;
                                                        env_refl = _e5642;
                                                        let _e5644 = n_16;
                                                        let _e5645 = up_10;
                                                        up_fac = clamp(((dot(_e5644, _e5645) * 0.5f) + 0.5f), 0f, 1f);
                                                        let _e5655 = gnd_col;
                                                        let _e5656 = sky_col;
                                                        let _e5659 = up_fac;
                                                        let _e5664 = ibl_amb;
                                                        bounce_floor = ((mix(_e5655, _e5656, vec3((0.25f + (0.55f * _e5659)))) * _e5664) * 0.72f);
                                                        let _e5669 = env_refl;
                                                        let _e5670 = bounce_floor;
                                                        env_refl = max(_e5669, _e5670);
                                                        let _e5673 = nv_r;
                                                        omv_r = (1f - _e5673);
                                                        let _e5678 = omv_r;
                                                        let _e5679 = omv_r;
                                                        let _e5681 = omv_r;
                                                        let _e5685 = refl_mask;
                                                        let _e5687 = refl_strength;
                                                        fres_refl = (((0.15f + (0.65f * ((_e5678 * _e5679) * _e5681))) * _e5685) * clamp((_e5687 * 0.42f), 0.18f, 0.88f));
                                                        let _e5695 = hemi_amb;
                                                        let _e5698 = up_fac;
                                                        let _e5702 = refl_mask;
                                                        satin_sheen = ((_e5695 * (0.07f + (0.08f * _e5698))) * _e5702);
                                                        let _e5705 = colour_4;
                                                        let _e5706 = env_refl;
                                                        let _e5707 = fres_refl;
                                                        let _e5711 = shade;
                                                        let _e5714 = satin_sheen;
                                                        let _e5716 = ao;
                                                        let _e5718 = draw;
                                                        colour_4 = (_e5705 + (((((_e5706 * _e5707) * mix(0.62f, 1f, _e5711)) + _e5714) * _e5716) * _e5718.up.w));
                                                    }
                                                }
                                                let _e5723 = ndl;
                                                let _e5726 = flags;
                                                if ((_e5723 > 0f) && ((_e5726 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e5731 = n_16;
                                                        n_hp = _e5731;
                                                        let _e5733 = view;
                                                        v_hp = _e5733;
                                                        let _e5735 = sun_8;
                                                        s_hp = _e5735;
                                                        let _e5737 = v_hp;
                                                        let _e5738 = s_hp;
                                                        let _e5739 = safe_half_vec(_e5737, _e5738);
                                                        h_v = _e5739;
                                                        let _e5741 = n_hp;
                                                        let _e5742 = v_hp;
                                                        nv_s = clamp(dot(_e5741, _e5742), 0f, 1f);
                                                        let _e5749 = nv_s;
                                                        omv_s = (1f - _e5749);
                                                        let _e5752 = omv_s;
                                                        let _e5753 = omv_s;
                                                        omv_s2_ = (_e5752 * _e5753);
                                                        let _e5756 = is_road_pix;
                                                        if _e5756 {
                                                            {
                                                                let _e5761 = flags;
                                                                if ((_e5761 & 16400u) == 0u) {
                                                                    {
                                                                        let _e5768 = draw;
                                                                        rp = unpack2x16float(bitcast<u32>(_e5768.params.w));
                                                                        let _e5774 = rp;
                                                                        let _e5778 = rp;
                                                                        let _e5783 = rp;
                                                                        let _e5788 = rp;
                                                                        if ((((_e5774.x > 0.01f) && (_e5778.x <= 4f)) && (_e5783.y >= 4f)) && (_e5788.y <= 256f)) {
                                                                            {
                                                                                let _e5793 = rp;
                                                                                road_spec_scale = _e5793.x;
                                                                                let _e5795 = rp;
                                                                                road_gloss = _e5795.y;
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                                if kMobileFast {
                                                                    local_87 = 48f;
                                                                } else {
                                                                    local_87 = 96f;
                                                                }
                                                                let _e5800 = local_87;
                                                                let _e5802 = eye_dist;
                                                                aa_gloss_cap = mix(_e5800, 18f, clamp((_e5802 / 90f), 0f, 1f));
                                                                let _e5810 = road_gloss;
                                                                let _e5811 = road_layer_gloss;
                                                                let _e5815 = aa_gloss_cap;
                                                                eff_gloss = min(max((_e5810 * _e5811), 6f), _e5815);
                                                                if kMobileFast {
                                                                    let _e5820 = omv_s2_;
                                                                    let _e5821 = omv_s2_;
                                                                    local_88 = (_e5820 * _e5821);
                                                                } else {
                                                                    let _e5823 = omv_s;
                                                                    local_88 = pow(_e5823, 3.5f);
                                                                }
                                                                let _e5827 = local_88;
                                                                fres_r = (0.05f + (0.42f * _e5827));
                                                                let _e5831 = n_hp;
                                                                let _e5832 = h_v;
                                                                nh_r = clamp(dot(_e5831, _e5832), 0f, 1f);
                                                                let _e5838 = nh_r;
                                                                let _e5839 = nh_r;
                                                                nh_r2_ = (_e5838 * _e5839);
                                                                let _e5844 = ndl;
                                                                let _e5848 = ndl;
                                                                road_sun_vis = (smoothstep(0f, 0.14f, _e5844) * mix(0.55f, 1f, _e5848));
                                                                if kMobileFast {
                                                                    let _e5852 = nh_r2_;
                                                                    let _e5853 = nh_r2_;
                                                                    local_89 = (_e5852 * _e5853);
                                                                } else {
                                                                    let _e5855 = nh_r;
                                                                    let _e5856 = eff_gloss;
                                                                    let _e5861 = safe_spec_pow(_e5855, max((_e5856 * 0.18f), 3.5f));
                                                                    local_89 = _e5861;
                                                                }
                                                                let _e5863 = local_89;
                                                                broad_spec = _e5863;
                                                                let _e5865 = nh_r;
                                                                let _e5866 = eff_gloss;
                                                                let _e5867 = safe_spec_pow(_e5865, _e5866);
                                                                let _e5870 = broad_spec;
                                                                let _e5874 = road_spec_scale;
                                                                let _e5878 = road_layer_spec;
                                                                let _e5880 = fres_r;
                                                                let _e5882 = spec_mask;
                                                                let _e5884 = road_spec_mod;
                                                                let _e5886 = road_sun_vis;
                                                                let _e5888 = shade;
                                                                spec_r = (((((((((_e5867 * 0.68f) + (_e5870 * 0.26f)) * (_e5874 / 0.72f)) * _e5878) * _e5880) * _e5882) * _e5884) * _e5886) * _e5888);
                                                                let _e5891 = spec_r;
                                                                if kMobileFast {
                                                                    local_90 = 1.15f;
                                                                } else {
                                                                    local_90 = 2.2f;
                                                                }
                                                                let _e5895 = local_90;
                                                                spec_r = min(_e5891, _e5895);
                                                                let _e5897 = colour_4;
                                                                let _e5898 = sun_col;
                                                                let _e5899 = spec_r;
                                                                let _e5902 = draw;
                                                                colour_4 = (_e5897 + ((_e5898 * f32(_e5899)) * _e5902.up.w));
                                                            }
                                                        } else {
                                                            let _e5909 = refl_strength;
                                                            if ((kWorldPassMode != 2i) && (_e5909 > 0.01f)) {
                                                                {
                                                                    let _e5913 = n_hp;
                                                                    let _e5914 = h_v;
                                                                    nh_g = clamp(dot(_e5913, _e5914), 0f, 1f);
                                                                    let _e5922 = omv_s2_;
                                                                    let _e5923 = omv_s;
                                                                    fres_g = (0.14f + (0.48f * (_e5922 * _e5923)));
                                                                    let _e5928 = nh_g;
                                                                    let _e5930 = safe_spec_pow(_e5928, 6.5f);
                                                                    let _e5933 = nh_g;
                                                                    let _e5935 = safe_spec_pow(_e5933, 36f);
                                                                    let _e5939 = fres_g;
                                                                    let _e5941 = refl_mask;
                                                                    let _e5943 = ndl;
                                                                    let _e5945 = shade;
                                                                    spec_g = ((((((_e5930 * 0.42f) + (_e5935 * 0.48f)) * _e5939) * _e5941) * _e5943) * _e5945);
                                                                    let _e5948 = colour_4;
                                                                    let _e5949 = sun_col;
                                                                    let _e5950 = spec_g;
                                                                    let _e5953 = draw;
                                                                    colour_4 = (_e5948 + ((_e5949 * f32(_e5950)) * _e5953.up.w));
                                                                }
                                                            } else {
                                                                let _e5958 = has_real_spec;
                                                                if _e5958 {
                                                                    {
                                                                        let _e5960 = t_1;
                                                                        inv_bt = (1f / max(_e5960.z, 0.02f));
                                                                        let _e5968 = t_1;
                                                                        let _e5970 = inv_bt;
                                                                        let _e5975 = t_1;
                                                                        let _e5977 = inv_bt;
                                                                        let _e5984 = t_1;
                                                                        let _e5986 = t_1;
                                                                        ochre_t = ((smoothstep(1.3f, 1.85f, (_e5968.x * _e5970)) * smoothstep(1.1f, 1.42f, (_e5975.y * _e5977))) * (1f - smoothstep(1.75f, 2.35f, (_e5984.x / max(_e5986.y, 0.02f)))));
                                                                        let _e5997 = ochre_t;
                                                                        matte_soil = mix(1f, 0.52f, _e5997);
                                                                        let _e6002 = layer_b_w;
                                                                        let _e6006 = layer_c_w;
                                                                        let _e6009 = matte_soil;
                                                                        terrain_layer_spec = ((mix(1f, 0.5f, _e6002) * mix(1f, 0.36f, _e6006)) * _e6009);
                                                                        let _e6014 = layer_b_w;
                                                                        let _e6017 = layer_c_w;
                                                                        let _e6027 = ochre_t;
                                                                        terrain_layer_gloss = (mix(14f, 8f, clamp(((_e6014 * 0.72f) + (_e6017 * 0.88f)), 0f, 1f)) * mix(1f, 0.45f, _e6027));
                                                                        if kEnableSsr {
                                                                            let _e6033 = spec_mask;
                                                                            let _e6036 = terrain_layer_spec;
                                                                            surf_gloss = clamp(((0.05f + (0.08f * _e6033)) * _e6036), 0f, 0.13f);
                                                                        }
                                                                        let _e6043 = omv_s2_;
                                                                        let _e6044 = omv_s2_;
                                                                        fres = (0.03f + (0.12f * (_e6043 * _e6044)));
                                                                        let _e6049 = n_hp;
                                                                        let _e6050 = h_v;
                                                                        let _e6052 = terrain_layer_gloss;
                                                                        let _e6053 = safe_spec_pow(dot(_e6049, _e6050), _e6052);
                                                                        let _e6054 = fres;
                                                                        let _e6056 = spec_mask;
                                                                        let _e6058 = terrain_layer_spec;
                                                                        let _e6060 = ndl;
                                                                        let _e6062 = shade;
                                                                        spec = ((((((_e6053 * _e6054) * _e6056) * _e6058) * _e6060) * _e6062) * 0.22f);
                                                                        let _e6067 = colour_4;
                                                                        let _e6068 = sun_col;
                                                                        let _e6069 = spec;
                                                                        let _e6072 = draw;
                                                                        colour_4 = (_e6067 + ((_e6068 * f32(_e6069)) * _e6072.up.w));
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
                                                    let _e6082 = local_91;
                                                    local_92 = _e6082;
                                                } else {
                                                    local_92 = 24i;
                                                }
                                                let _e6085 = local_92;
                                                hl_cap = _e6085;
                                                let _e6087 = headlights;
                                                let _e6093 = hl_cap;
                                                hl_count = min(i32((_e6087.count_night.x + 0.5f)), _e6093);
                                                let _e6096 = headlights;
                                                hl_night = _e6096.count_night.y;
                                                if (kWorldPassMode == 2i) {
                                                    local_93 = 42f;
                                                } else {
                                                    local_93 = 75f;
                                                }
                                                let _e6105 = local_93;
                                                hl_max_dist = _e6105;
                                                let _e6110 = hl_count;
                                                let _e6114 = hl_night;
                                                if kMobileFast {
                                                    local_94 = 0.02f;
                                                } else {
                                                    local_94 = 0.004f;
                                                }
                                                let _e6118 = local_94;
                                                let _e6122 = eye_dist;
                                                let _e6123 = hl_max_dist;
                                                let _e6125 = flags;
                                                if ((((!(kEnvProbe) && !(kWorldDayOnly)) && (_e6110 > 0i)) && (_e6114 > _e6118)) && (!(kMobileFast) || ((_e6122 < _e6123) && ((_e6125 & kFlagBillboard) == 0u)))) {
                                                    {
                                                        loop {
                                                            let _e6137 = i_6;
                                                            let _e6138 = hl_count;
                                                            if !((_e6137 < _e6138)) {
                                                                break;
                                                            }
                                                            {
                                                                let _e6144 = i_6;
                                                                let _e6147 = headlights.beams[_e6144];
                                                                origin_2 = _e6147.origin_range.xyz;
                                                                let _e6151 = i_6;
                                                                let _e6154 = headlights.beams[_e6151];
                                                                range_2 = _e6154.origin_range.w;
                                                                let _e6158 = v_position_1;
                                                                let _e6159 = origin_2;
                                                                to_p_2 = (_e6158 - _e6159);
                                                                let _e6162 = to_p_2;
                                                                let _e6163 = to_p_2;
                                                                d2_2 = dot(_e6162, _e6163);
                                                                let _e6166 = d2_2;
                                                                let _e6167 = range_2;
                                                                let _e6168 = range_2;
                                                                let _e6171 = d2_2;
                                                                if ((_e6166 >= (_e6167 * _e6168)) || (_e6171 < 0.04f)) {
                                                                    continue;
                                                                }
                                                                let _e6175 = i_6;
                                                                let _e6178 = headlights.beams[_e6175];
                                                                bdir_1 = _e6178.dir_power.xyz;
                                                                let _e6182 = to_p_2;
                                                                let _e6183 = bdir_1;
                                                                fwd_dot = dot(_e6182, _e6183);
                                                                let _e6186 = fwd_dot;
                                                                if (_e6186 <= 0.15f) {
                                                                    continue;
                                                                }
                                                                let _e6189 = i_6;
                                                                let _e6192 = headlights.beams[_e6189];
                                                                let _e6194 = v_position_1;
                                                                c_16 = (_e6192.proj * vec4<f32>(_e6194.x, _e6194.y, _e6194.z, 1f));
                                                                let _e6202 = c_16;
                                                                if (_e6202.w <= 0.05f) {
                                                                    continue;
                                                                }
                                                                let _e6206 = c_16;
                                                                let _e6208 = c_16;
                                                                buv_2 = (((_e6206.xy / vec2(_e6208.w)) * 0.5f) + vec2(0.5f));
                                                                let _e6218 = buv_2;
                                                                let _e6222 = buv_2;
                                                                let _e6227 = buv_2;
                                                                let _e6232 = buv_2;
                                                                if ((((_e6218.x <= 0f) || (_e6222.x >= 1f)) || (_e6227.y <= 0f)) || (_e6232.y >= 1f)) {
                                                                    continue;
                                                                }
                                                                let _e6237 = buv_2;
                                                                let _e6238 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e6237);
                                                                ck_2 = _e6238;
                                                                let _e6240 = ck_2;
                                                                let _e6242 = ck_2;
                                                                let _e6245 = ck_2;
                                                                let _e6248 = ck_2;
                                                                pattern_1 = (max(max(_e6240.x, _e6242.y), _e6245.z) * max(_e6248.w, 0.25f));
                                                                let _e6254 = d2_2;
                                                                dist_2 = sqrt(_e6254);
                                                                let _e6258 = dist_2;
                                                                let _e6259 = range_2;
                                                                att_2 = pow(clamp((1f - (_e6258 / _e6259)), 0f, 1f), 1.42f);
                                                                let _e6270 = buv_2;
                                                                let _e6276 = buv_2;
                                                                let _e6283 = buv_2;
                                                                let _e6290 = buv_2;
                                                                edge_2 = (((smoothstep(0f, 0.16f, _e6270.x) * (1f - smoothstep(0.84f, 1f, _e6276.x))) * smoothstep(0f, 0.14f, _e6283.y)) * (1f - smoothstep(0.86f, 1f, _e6290.y)));
                                                                let _e6296 = n_16;
                                                                let _e6297 = to_p_2;
                                                                let _e6299 = dist_2;
                                                                nl_hl_2 = dot(_e6296, vec3<f32>((-(_e6297) / vec3(_e6299))));
                                                                let _e6308 = nl_hl_2;
                                                                let _e6312 = nl_hl_2;
                                                                facing_2 = (smoothstep(-0.05f, 0.04f, _e6308) * mix(0.32f, 1f, clamp(_e6312, 0f, 1f)));
                                                                let _e6319 = hl_sum;
                                                                let _e6320 = i_6;
                                                                let _e6323 = headlights.beams[_e6320];
                                                                let _e6331 = pattern_1;
                                                                let _e6333 = att_2;
                                                                let _e6335 = edge_2;
                                                                let _e6337 = facing_2;
                                                                let _e6339 = i_6;
                                                                let _e6342 = headlights.beams[_e6339];
                                                                hl_sum = (_e6319 + ((((((_e6323.color.xyz * vec3<f32>(1f, 0.98f, 0.94f)) * _e6331) * _e6333) * _e6335) * _e6337) * _e6342.dir_power.w));
                                                            }
                                                            continuing {
                                                                let _e6141 = i_6;
                                                                i_6 = (_e6141 + 1i);
                                                            }
                                                        }
                                                        let _e6347 = hl_sum;
                                                        let _e6350 = hl_sum;
                                                        hl_sum = (_e6347 / (vec3(1f) + (_e6350 * 0.14f)));
                                                        let _e6355 = is_road_pix;
                                                        if _e6355 {
                                                            let _e6356 = hl_sum;
                                                            let _e6358 = road_layer_spec;
                                                            let _e6360 = road_spec_mod;
                                                            let _e6362 = spec_mask;
                                                            local_95 = (_e6356 * (((0.12f * _e6358) * _e6360) * max(_e6362, 0.35f)));
                                                        } else {
                                                            local_95 = vec3(0f);
                                                        }
                                                        let _e6370 = local_95;
                                                        hl_road_spec = _e6370;
                                                        let _e6372 = colour_4;
                                                        let _e6373 = albedo_shaded;
                                                        let _e6374 = hl_sum;
                                                        let _e6376 = hl_road_spec;
                                                        let _e6378 = hl_night;
                                                        let _e6380 = draw;
                                                        colour_4 = (_e6372 + ((((_e6373 * _e6374) + _e6376) * _e6378) * _e6380.up.w));
                                                    }
                                                }
                                                if kMobileFast {
                                                    local_96 = 2i;
                                                } else {
                                                    local_96 = 6i;
                                                }
                                                let _e6388 = local_96;
                                                dyn_cap = _e6388;
                                                let _e6390 = frame;
                                                let _e6397 = dyn_cap;
                                                dyn_count = clamp(i32((_e6390.dyn_light_meta.x + 0.5f)), 0i, _e6397);
                                                let _e6403 = dyn_count;
                                                let _e6407 = flags;
                                                if (((!(kEnvProbe) && !(kWorldDayOnly)) && (_e6403 > 0i)) && ((_e6407 & kFlagBillboard) == 0u)) {
                                                    {
                                                        let _e6418 = is_road_pix;
                                                        if _e6418 {
                                                            local_97 = 24f;
                                                        } else {
                                                            local_97 = 14f;
                                                        }
                                                        let _e6422 = local_97;
                                                        w_spec_pow = _e6422;
                                                        let _e6424 = is_road_pix;
                                                        if _e6424 {
                                                            let _e6426 = road_layer_spec;
                                                            let _e6428 = road_spec_mod;
                                                            let _e6430 = spec_mask;
                                                            local_100 = (((0.28f * _e6426) * _e6428) * _e6430);
                                                        } else {
                                                            let _e6432 = refl_strength;
                                                            if (_e6432 > 0.01f) {
                                                                let _e6436 = refl_mask;
                                                                local_99 = (0.35f * _e6436);
                                                            } else {
                                                                let _e6438 = has_real_spec;
                                                                if _e6438 {
                                                                    let _e6440 = spec_mask;
                                                                    local_98 = (0.12f * _e6440);
                                                                } else {
                                                                    local_98 = 0f;
                                                                }
                                                                let _e6444 = local_98;
                                                                local_99 = _e6444;
                                                            }
                                                            let _e6446 = local_99;
                                                            local_100 = _e6446;
                                                        }
                                                        let _e6448 = local_100;
                                                        w_spec_gain = _e6448;
                                                        let _e6450 = frame;
                                                        if (_e6450.ground_color.w >= -0.5f) {
                                                            local_101 = 1f;
                                                        } else {
                                                            local_101 = 0f;
                                                        }
                                                        let _e6459 = local_101;
                                                        let _e6462 = up_10;
                                                        let _e6463 = sun_8;
                                                        let _e6468 = frame;
                                                        day_sun_w = ((_e6459 * smoothstep(0.06f, 0.3f, dot(_e6462, _e6463))) * (1f - clamp(_e6468.sky_color.w, 0f, 1f)));
                                                        loop {
                                                            let _e6479 = i_7;
                                                            let _e6480 = dyn_count;
                                                            if !((_e6479 < _e6480)) {
                                                                break;
                                                            }
                                                            {
                                                                let _e6486 = i_7;
                                                                let _e6489 = frame.dyn_light_pos[_e6486];
                                                                lpos = _e6489.xyz;
                                                                let _e6492 = i_7;
                                                                let _e6495 = frame.dyn_light_pos[_e6492];
                                                                radius = max(_e6495.w, 0.5f);
                                                                let _e6500 = lpos;
                                                                let _e6501 = v_position_1;
                                                                to_l = (_e6500 - _e6501);
                                                                let _e6504 = to_l;
                                                                let _e6505 = to_l;
                                                                d2_3 = dot(_e6504, _e6505);
                                                                let _e6508 = radius;
                                                                let _e6509 = radius;
                                                                r2_ = (_e6508 * _e6509);
                                                                let _e6512 = d2_3;
                                                                let _e6513 = r2_;
                                                                let _e6515 = d2_3;
                                                                if ((_e6512 >= _e6513) || (_e6515 < 0.0001f)) {
                                                                    continue;
                                                                }
                                                                let _e6519 = d2_3;
                                                                dist_3 = sqrt(_e6519);
                                                                let _e6522 = to_l;
                                                                let _e6523 = dist_3;
                                                                L = vec3<f32>((_e6522 / vec3(_e6523)));
                                                                let _e6528 = n_16;
                                                                let _e6529 = L;
                                                                ndl_l = max(dot(_e6528, _e6529), 0f);
                                                                let _e6534 = ndl_l;
                                                                if (_e6534 <= 0.001f) {
                                                                    continue;
                                                                }
                                                                let _e6537 = d2_3;
                                                                let _e6538 = r2_;
                                                                ratio = f32((_e6537 / _e6538));
                                                                let _e6543 = ratio;
                                                                let _e6544 = ratio;
                                                                win = clamp((1f - (_e6543 * _e6544)), 0f, 1f);
                                                                let _e6551 = win;
                                                                let _e6552 = win;
                                                                let _e6556 = d2_3;
                                                                att_3 = ((_e6551 * _e6552) / f32((1f + (0.28f * _e6556))));
                                                                let _e6562 = i_7;
                                                                let _e6565 = frame.dyn_light_col[_e6562];
                                                                raw_lc = _e6565.xyz;
                                                                let _e6568 = raw_lc;
                                                                let _e6570 = raw_lc;
                                                                let _e6575 = raw_lc;
                                                                let _e6577 = raw_lc;
                                                                is_red_brake = ((_e6568.x > (_e6570.y * 4.5f)) && (_e6575.x > (_e6577.z * 6f)));
                                                                let _e6584 = is_red_brake;
                                                                if _e6584 {
                                                                    let _e6587 = day_sun_w;
                                                                    local_102 = mix(1f, 0.05f, _e6587);
                                                                } else {
                                                                    let _e6591 = day_sun_w;
                                                                    local_102 = mix(1f, 0.65f, _e6591);
                                                                }
                                                                let _e6594 = local_102;
                                                                dyn_day_atten = _e6594;
                                                                let _e6596 = raw_lc;
                                                                let _e6597 = att_3;
                                                                let _e6598 = dyn_day_atten;
                                                                lcol = (_e6596 * (_e6597 * _e6598));
                                                                let _e6602 = dyn_diff;
                                                                let _e6603 = lcol;
                                                                let _e6604 = ndl_l;
                                                                dyn_diff = (_e6602 + (_e6603 * _e6604));
                                                                let _e6608 = w_spec_gain;
                                                                if (!(kMobileFast) && (_e6608 > 0.005f)) {
                                                                    {
                                                                        let _e6612 = L;
                                                                        let _e6613 = view;
                                                                        let _e6614 = safe_half_vec(_e6612, _e6613);
                                                                        H_l = _e6614;
                                                                        let _e6616 = n_16;
                                                                        let _e6617 = H_l;
                                                                        nh_l = clamp(dot(_e6616, _e6617), 0f, 1f);
                                                                        let _e6623 = i_7;
                                                                        let _e6626 = frame.dyn_light_col[_e6623];
                                                                        spec_s = max(_e6626.w, 0f);
                                                                        let _e6631 = dyn_spec;
                                                                        let _e6632 = lcol;
                                                                        let _e6633 = nh_l;
                                                                        let _e6634 = w_spec_pow;
                                                                        let _e6635 = safe_spec_pow(_e6633, _e6634);
                                                                        let _e6638 = w_spec_gain;
                                                                        let _e6639 = ndl_l;
                                                                        let _e6641 = spec_s;
                                                                        dyn_spec = (_e6631 + ((_e6632 * f32(_e6635)) * ((_e6638 * _e6639) * _e6641)));
                                                                    }
                                                                }
                                                            }
                                                            continuing {
                                                                let _e6483 = i_7;
                                                                i_7 = (_e6483 + 1i);
                                                            }
                                                        }
                                                        let _e6645 = colour_4;
                                                        let _e6646 = albedo_shaded;
                                                        let _e6647 = dyn_diff;
                                                        let _e6649 = dyn_spec;
                                                        let _e6651 = ao;
                                                        let _e6653 = draw;
                                                        colour_4 = (_e6645 + ((((_e6646 * _e6647) + _e6649) * _e6651) * _e6653.up.w));
                                                    }
                                                }
                                                let _e6658 = has_em;
                                                if _e6658 {
                                                    {
                                                        let _e6659 = v_emissive_thresh_1;
                                                        let _e6662 = v_emissive_thresh_1;
                                                        let _e6665 = frame;
                                                        lit_flag = smoothstep((_e6659 - 0.04f), (_e6662 + 0.04f), _e6665.sky_color.w);
                                                        let _e6670 = lit_flag;
                                                        let _e6671 = emissive_force;
                                                        em_gain = max(_e6670, _e6671);
                                                        let _e6674 = em_gain;
                                                        if (_e6674 > 0.002f) {
                                                            {
                                                                let _e6677 = v_uv0_1;
                                                                let _e6678 = draw;
                                                                em_uv_1 = (_e6677 * _e6678.tint.xy);
                                                                let _e6683 = has_lm;
                                                                if _e6683 {
                                                                    let _e6684 = em_uv_1;
                                                                    let _e6685 = textureSample(layer_c_tex, layer_c_smp, _e6684);
                                                                    local_103 = _e6685.xyz;
                                                                } else {
                                                                    let _e6687 = em_uv_1;
                                                                    let _e6688 = textureSample(light_map_tex, light_map_smp, _e6687);
                                                                    local_103 = _e6688.xyz;
                                                                }
                                                                let _e6691 = local_103;
                                                                em_1 = _e6691;
                                                                let _e6693 = colour_4;
                                                                let _e6694 = em_1;
                                                                let _e6695 = em_gain;
                                                                let _e6699 = draw;
                                                                colour_4 = (_e6693 + (((_e6694 * _e6695) * 1.6f) * _e6699.up.w));
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e6708 = frame;
                                                let _e6715 = has_lm;
                                                let _e6716 = has_em;
                                                if (((!(kWorldDayOnly) && (kWorldPassMode != 2i)) && (_e6708.ground_color.w < -0.5f)) && (_e6715 || _e6716)) {
                                                    {
                                                        let _e6719 = draw;
                                                        ip = unpack2x16float(bitcast<u32>(_e6719.params.w));
                                                        let _e6725 = frame;
                                                        amb = _e6725.ambient_color.xyz;
                                                        let _e6729 = has_lm;
                                                        if _e6729 {
                                                            {
                                                                let _e6730 = flags;
                                                                if ((_e6730 & kFlagAoMap) != 0u) {
                                                                    let _e6734 = v_uv2_1;
                                                                    let _e6735 = textureSample(ao_map_tex, ao_map_smp, _e6734);
                                                                    local_104 = _e6735.y;
                                                                } else {
                                                                    local_104 = 1f;
                                                                }
                                                                let _e6739 = local_104;
                                                                ao_i = _e6739;
                                                                let _e6741 = t_1;
                                                                let _e6743 = ip;
                                                                let _e6746 = v_uv2_1;
                                                                let _e6747 = sample_light_map_clamp(_e6746);
                                                                let _e6749 = ao_i;
                                                                let _e6752 = amb;
                                                                colour_4 = ((_e6741.xyz * _e6743.x) * (_e6747.xyz + ((_e6749 + 0.05f) * _e6752)));
                                                                let _e6756 = has_em;
                                                                if _e6756 {
                                                                    let _e6757 = colour_4;
                                                                    let _e6758 = v_uv0_1;
                                                                    let _e6759 = draw;
                                                                    let _e6763 = textureSample(layer_c_tex, layer_c_smp, (_e6758 * _e6759.tint.xy));
                                                                    let _e6765 = ip;
                                                                    colour_4 = (_e6757 + (_e6763.xyz * _e6765.x));
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e6769 = t_1;
                                                                let _e6771 = ip;
                                                                let _e6774 = amb;
                                                                let _e6776 = v_uv0_1;
                                                                let _e6777 = draw;
                                                                let _e6781 = textureSample(light_map_tex, light_map_smp, (_e6776 * _e6777.tint.xy));
                                                                let _e6783 = ip;
                                                                colour_4 = (((_e6769.xyz * _e6771.x) * _e6774) + (_e6781.xyz * _e6783.x));
                                                            }
                                                        }
                                                        let _e6787 = colour_4;
                                                        let _e6788 = draw;
                                                        colour_4 = (_e6787 * _e6788.up.w);
                                                    }
                                                }
                                                let _e6792 = colour_4;
                                                let _e6793 = eye_dist;
                                                let _e6794 = view;
                                                let _e6796 = up_10;
                                                let _e6797 = sun_8;
                                                let _e6798 = apply_haze_dir(_e6792, _e6793, -(_e6794), _e6796, _e6797);
                                                colour_4 = _e6798;
                                                let _e6805 = blend_2;
                                                if ((kWorldPassMode == 2i) || ((kWorldPassMode == 3i) && (_e6805 == kCoverage))) {
                                                    {
                                                        let _e6809 = a2c_alpha;
                                                        alpha = _e6809;
                                                    }
                                                } else {
                                                    let _e6815 = blend_2;
                                                    if (((kWorldPassMode == 3i) || (kWorldPassMode == 5i)) && (_e6815 == kAlpha)) {
                                                        {
                                                            let _e6818 = flags;
                                                            let _e6822 = flags;
                                                            if (((_e6818 & kFlagVertexFade) != 0u) && ((_e6822 & kFlagDecalNoise) != 0u)) {
                                                                {
                                                                    let _e6827 = draw;
                                                                    c4_ = unpack2x16float(bitcast<u32>(_e6827.params.w));
                                                                    let _e6833 = v_uv0_1;
                                                                    let _e6834 = draw;
                                                                    let _e6838 = textureSample(splat_map_tex, splat_map_smp, (_e6833 * _e6834.tint.zw));
                                                                    mask_s = _e6838;
                                                                    let _e6840 = c4_;
                                                                    if (_e6840.y < 0f) {
                                                                        {
                                                                            let _e6844 = mask_s;
                                                                            if (_e6844.w < 0.99f) {
                                                                                let _e6848 = mask_s;
                                                                                local_105 = _e6848.w;
                                                                            } else {
                                                                                let _e6850 = mask_s;
                                                                                local_105 = dot(_e6850.xyz, vec3(0.3333f));
                                                                            }
                                                                            let _e6856 = local_105;
                                                                            mask_val = _e6856;
                                                                            let _e6858 = t_1;
                                                                            let _e6860 = mask_val;
                                                                            let _e6864 = v_colour_1;
                                                                            alpha = ((_e6858.w * _e6860) * smoothstep(0.02f, 0.98f, clamp(_e6864.w, 0f, 1f)));
                                                                        }
                                                                    } else {
                                                                        {
                                                                            let _e6871 = mask_s;
                                                                            if (_e6871.w < 0.99f) {
                                                                                let _e6875 = mask_s;
                                                                                local_106 = _e6875.w;
                                                                            } else {
                                                                                let _e6877 = mask_s;
                                                                                local_106 = dot(_e6877.xyz, vec3(0.3333f));
                                                                            }
                                                                            let _e6883 = local_106;
                                                                            noise_v = _e6883;
                                                                            let _e6885 = c4_;
                                                                            gain = min(abs(_e6885.x), 3.5f);
                                                                            let _e6891 = c4_;
                                                                            namp = min(abs(_e6891.y), 2.5f);
                                                                            let _e6898 = gain;
                                                                            let _e6899 = v_colour_1;
                                                                            let _e6905 = namp;
                                                                            let _e6906 = noise_v;
                                                                            fade = clamp(((0.5f + (_e6898 * (_e6899.w - 0.5f))) - (_e6905 * (_e6906 - 0.5f))), 0f, 1f);
                                                                            let _e6915 = t_1;
                                                                            let _e6917 = fade;
                                                                            alpha = (_e6915.w * _e6917);
                                                                        }
                                                                    }
                                                                }
                                                            } else {
                                                                let _e6919 = flags;
                                                                if ((_e6919 & kFlagRoad) != 0u) {
                                                                    {
                                                                        let _e6924 = v_colour_1;
                                                                        let _e6933 = eye_dist;
                                                                        alpha = ((1f - clamp(_e6924.z, 0f, 1f)) * (1f - smoothstep(100f, 200f, f32(_e6933))));
                                                                    }
                                                                } else {
                                                                    let _e6938 = flags;
                                                                    if ((_e6938 & kFlagVertexLit) != 0u) {
                                                                        {
                                                                            let _e6942 = t_1;
                                                                            alpha = clamp(_e6942.w, 0f, 1f);
                                                                        }
                                                                    } else {
                                                                        {
                                                                            let _e6947 = t_1;
                                                                            let _e6949 = flags;
                                                                            if ((_e6949 & kFlagVertexFade) != 0u) {
                                                                                let _e6953 = v_colour_1;
                                                                                local_107 = _e6953.x;
                                                                            } else {
                                                                                let _e6955 = v_colour_1;
                                                                                local_107 = _e6955.w;
                                                                            }
                                                                            let _e6958 = local_107;
                                                                            alpha = (_e6947.w * _e6958);
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e6960 = colour_4;
                                                let _e6961 = out_rgb(_e6960);
                                                encoded_2 = _e6961;
                                                let _e6963 = blend_2;
                                                if (_e6963 == kAlpha) {
                                                    {
                                                        let _e6965 = encoded_2;
                                                        let _e6966 = alpha;
                                                        let _e6967 = (_e6965 * _e6966);
                                                        let _e6968 = alpha;
                                                        out_color = vec4<f32>(_e6967.x, _e6967.y, _e6967.z, _e6968);
                                                        return;
                                                    }
                                                } else {
                                                    let _e6973 = blend_2;
                                                    if ((_e6973 == kOpaque) && kLinearOut) {
                                                        {
                                                            let _e6976 = encoded_2;
                                                            let _e6977 = surf_gloss;
                                                            out_color = vec4<f32>(_e6976.x, _e6976.y, _e6976.z, _e6977);
                                                            return;
                                                        }
                                                    } else {
                                                        {
                                                            let _e6982 = encoded_2;
                                                            let _e6983 = alpha;
                                                            out_color = vec4<f32>(_e6982.x, _e6982.y, _e6982.z, _e6983);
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
