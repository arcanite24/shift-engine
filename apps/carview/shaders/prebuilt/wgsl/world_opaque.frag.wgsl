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
    let _e211 = dxy_1;
    dxy_h = vec2<f32>(_e211);
    let _e215 = dxy_h;
    let _e216 = dxy_h;
    nz = sqrt(max((1f - dot(_e215, _e216)), 0.01f));
    let _e223 = n_7;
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
        let _e268 = n_7;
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
        let _e307 = n_7;
        local_18 = _e307;
    }
    let _e309 = local_18;
    return _e309;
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
    let _e209 = n_9;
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

fn perturb_normal_dxy(n_10: vec3<f32>, pos: vec3<f32>, uv_8: vec2<f32>, dxy_4: vec2<f32>) -> vec3<f32> {
    var n_11: vec3<f32>;
    var pos_1: vec3<f32>;
    var uv_9: vec2<f32>;
    var dxy_5: vec2<f32>;

    n_11 = n_10;
    pos_1 = pos;
    uv_9 = uv_8;
    dxy_5 = dxy_4;
    let _e207 = n_11;
    let _e208 = pos_1;
    let _e209 = dpdx(_e208);
    let _e210 = pos_1;
    let _e211 = dpdy(_e210);
    let _e212 = uv_9;
    let _e213 = dxy_5;
    let _e214 = perturb_normal_dxy_dp(_e207, _e209, _e211, _e212, _e213);
    return _e214;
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
    let _e207 = n_13;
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

fn hex_hash22_(p_12: vec2<f32>) -> vec2<f32> {
    var p_13: vec2<f32>;
    var p3_: vec3<f32>;

    p_13 = p_12;
    let _e201 = p_13;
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
    var local_45: vec3<f32>;
    var sh_pos: vec3<f32>;
    var local_46: vec3<f32>;
    var s_val: f32;
    var local_47: f32;
    var local_48: f32;
    var shade: f32;
    var local_49: f32;
    var ibl_amb: f32;
    var is_prop_pix: bool;
    var is_veg_pix: bool;
    var local_50: f32;
    var day_bounce: f32;
    var local_51: f32;
    var local_52: f32;
    var amb_day_gain: f32;
    var local_53: vec3<f32>;
    var hemi_amb: vec3<f32>;
    var emissive_force: f32;
    var has_lm: bool;
    var has_em: bool;
    var lm_irrad: vec3<f32> = vec3(0f);
    var lm_gain: f32;
    var is_terrain_or_road: bool;
    var local_54: f32;
    var vcol_a_dark: f32;
    var albedo_shaded: vec3<f32>;
    var local_55: vec3<f32>;
    var sh_amb_mod: vec3<f32>;
    var local_56: f32;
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
    var local_57: f32;
    var dirt_road: f32;
    var road_asphalt_w: f32;
    var road_day: f32;
    var nv_road: f32;
    var road_refl_dir: vec3<f32>;
    var rs_dot: f32;
    var rs2_: f32;
    var local_58: f32;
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
    var local_59: vec3<f32>;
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
    var local_60: f32;
    var aa_gloss_cap: f32;
    var eff_gloss: f32;
    var local_61: f32;
    var fres_r: f32;
    var nh_r: f32;
    var nh_r2_: f32;
    var road_sun_vis: f32;
    var local_62: f32;
    var broad_spec: f32;
    var spec_r: f32;
    var local_63: f32;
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
    var local_64: i32;
    var local_65: i32;
    var hl_cap: i32;
    var hl_count: i32;
    var hl_night: f32;
    var local_66: f32;
    var hl_max_dist: f32;
    var local_67: f32;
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
    var att: f32;
    var edge: f32;
    var nl_hl: f32;
    var facing: f32;
    var local_68: vec3<f32>;
    var hl_road_spec: vec3<f32>;
    var local_69: i32;
    var dyn_cap: i32;
    var dyn_count: i32;
    var dyn_diff: vec3<f32> = vec3(0f);
    var dyn_spec: vec3<f32> = vec3(0f);
    var local_70: f32;
    var w_spec_pow: f32;
    var local_71: f32;
    var local_72: f32;
    var local_73: f32;
    var w_spec_gain: f32;
    var local_74: f32;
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
    var local_75: f32;
    var dyn_day_atten: f32;
    var lcol: vec3<f32>;
    var H_l: vec3<f32>;
    var nh_l: f32;
    var spec_s: f32;
    var lit_flag: f32;
    var em_gain: f32;
    var em_uv: vec2<f32>;
    var local_76: vec3<f32>;
    var em: vec3<f32>;
    var ip: vec2<f32>;
    var amb: vec3<f32>;
    var local_77: f32;
    var ao_i: f32;
    var alpha: f32 = 1f;
    var encoded: vec3<f32>;

    let _e199 = draw;
    blend_1 = (u32((_e199.params.x + 0.5f)) & 3u);
    let _e208 = draw;
    flags = u32(round(_e208.params.y));
    need_quad_uv_deriv = (!(kMobileFast) && (kWorldPassMode != 4i));
    need_quad_pos_deriv = (!(kMobileFast) && (kWorldPassMode != 4i));
    let _e224 = need_quad_pos_deriv;
    if _e224 {
        let _e225 = v_position_1;
        let _e226 = dpdx(_e225);
        local_19 = _e226;
    } else {
        local_19 = vec3(0f);
    }
    let _e230 = local_19;
    dp1_quad = _e230;
    let _e232 = need_quad_pos_deriv;
    if _e232 {
        let _e233 = v_position_1;
        let _e234 = dpdy(_e233);
        local_20 = _e234;
    } else {
        local_20 = vec3(0f);
    }
    let _e238 = local_20;
    dp2_quad = _e238;
    let _e240 = need_quad_uv_deriv;
    if _e240 {
        let _e241 = v_uv0_1;
        let _e242 = dpdx(_e241);
        local_21 = _e242;
    } else {
        local_21 = vec2(0f);
    }
    let _e246 = local_21;
    uv0_dx_quad = _e246;
    let _e248 = need_quad_uv_deriv;
    if _e248 {
        let _e249 = v_uv0_1;
        let _e250 = dpdy(_e249);
        local_22 = _e250;
    } else {
        local_22 = vec2(0f);
    }
    let _e254 = local_22;
    uv0_dy_quad = _e254;
    let _e256 = draw;
    up_10 = normalize(_e256.up.xyz);
    let _e261 = draw;
    sun_8 = normalize(_e261.sun.xyz);
    let _e266 = frame;
    let _e269 = v_position_1;
    to_eye = (_e266.eye.xyz - _e269);
    let _e272 = to_eye;
    eye_dist = length(_e272);
    let _e275 = to_eye;
    let _e276 = eye_dist;
    view = vec3<f32>((_e275 / vec3(max(_e276, 0.0001f))));
    let _e284 = v_normal_1;
    let _e285 = v_normal_1;
    if (dot(_e284, _e285) > 0.00000001f) {
        {
            let _e289 = v_normal_1;
            n_geom = normalize(_e289);
        }
    } else {
        {
            let _e291 = dp1_quad;
            let _e292 = dp2_quad;
            fn_ = cross(_e291, _e292);
            let _e295 = fn_;
            let _e296 = fn_;
            if (dot(_e295, _e296) > 0.0000000001f) {
                let _e300 = fn_;
                local_23 = vec3<f32>(normalize(_e300));
            } else {
                let _e303 = up_10;
                local_23 = _e303;
            }
            let _e305 = local_23;
            n_geom = _e305;
        }
    }
    let _e306 = blend_1;
    let _e308 = flags;
    let _e313 = flags;
    let _e318 = n_geom;
    let _e319 = view;
    if ((((_e306 == kCoverage) || ((_e308 & kFlagAnimFlag) != 0u)) && ((_e313 & kFlagBillboard) == 0u)) && (dot(_e318, _e319) < 0f)) {
        {
            let _e324 = n_geom;
            n_geom = -(_e324);
        }
    }
    let _e326 = frame;
    if (_e326.sun_color.w >= 0f) {
        let _e331 = frame;
        local_24 = _e331.sun_color.xyz;
    } else {
        local_24 = kSunColour;
    }
    let _e335 = local_24;
    sun_col = _e335;
    let _e337 = frame;
    if (_e337.sun_color.w >= 0f) {
        let _e342 = frame;
        local_25 = _e342.sky_color.xyz;
    } else {
        local_25 = kSkyColour;
    }
    let _e346 = local_25;
    sky_col = _e346;
    let _e348 = frame;
    if (_e348.sun_color.w >= 0f) {
        let _e353 = frame;
        local_26 = _e353.ground_color.xyz;
    } else {
        local_26 = kGroundColour;
    }
    let _e357 = local_26;
    gnd_col = _e357;
    let _e359 = frame;
    if (_e359.sun_color.w >= 0f) {
        let _e364 = frame;
        local_27 = clamp(_e364.sun_color.w, 0f, 1f);
    } else {
        let _e370 = frame;
        local_27 = clamp(_e370.shadow.z, 0f, 1f);
    }
    let _e377 = local_27;
    shadow_scale = _e377;
    let _e396 = v_uv0_1;
    let _e397 = draw;
    uv_b_saved = (_e396 * _e397.tint.zw);
    let _e413 = flags;
    if ((_e413 & kFlagTextured) != 0u) {
        {
            let _e424 = frame;
            hex_global = ((((kEnableHexTiling && (kWorldPassMode != 2i)) && !(kEnvProbe)) && !(kMobileFast)) && (_e424.shadow_bias.z > 0.5f));
            let _e431 = hex_global;
            let _e432 = flags;
            let _e440 = flags;
            if ((_e431 && ((_e432 & 12u) != 0u)) && ((_e440 & 1048608u) == 0u)) {
                {
                    let _e450 = n_geom;
                    let _e451 = up_10;
                    ny_w = smoothstep(0.72f, 0.84f, abs(dot(_e450, _e451)));
                    let _e459 = eye_dist;
                    dist_w = (1f - smoothstep(180f, 220f, f32(_e459)));
                    let _e464 = ny_w;
                    let _e465 = dist_w;
                    hex_blend = (_e464 * _e465);
                }
            }
            let _e467 = hex_blend;
            use_hex = (_e467 > 0.001f);
            let _e470 = v_uv0_1;
            let _e471 = draw;
            uv_a = (_e470 * _e471.tint.xy);
            let _e476 = hex_global;
            if _e476 {
                {
                    let _e477 = uv0_dx_quad;
                    let _e478 = draw;
                    uv_a_dx = (_e477 * _e478.tint.xy);
                    let _e483 = uv0_dy_quad;
                    let _e484 = draw;
                    uv_a_dy = (_e483 * _e484.tint.xy);
                    let _e489 = use_hex;
                    if _e489 {
                        {
                            loop {
                                {
                                    let _e491 = uv_a;
                                    let _e494 = hex_tile_setup(_e491, (&_bw));
                                    hex_a = _e494;
                                    let _e495 = hex_a;
                                    let _e497 = hex_a;
                                    let _e499 = uv_a_dx;
                                    let _e500 = hex_rot_v(_e497.cs1_, _e499);
                                    let _e501 = hex_a;
                                    let _e503 = uv_a_dy;
                                    let _e504 = hex_rot_v(_e501.cs1_, _e503);
                                    let _e505 = textureSampleGrad(albedo_tex, albedo_smp, _e495.uv1_, _e500, _e504);
                                    _c1_ = _e505;
                                    let _e507 = hex_a;
                                    let _e509 = hex_a;
                                    let _e511 = uv_a_dx;
                                    let _e512 = hex_rot_v(_e509.cs2_, _e511);
                                    let _e513 = hex_a;
                                    let _e515 = uv_a_dy;
                                    let _e516 = hex_rot_v(_e513.cs2_, _e515);
                                    let _e517 = textureSampleGrad(albedo_tex, albedo_smp, _e507.uv2_, _e512, _e516);
                                    _c2_ = _e517;
                                    let _e519 = hex_a;
                                    let _e521 = hex_a;
                                    let _e523 = uv_a_dx;
                                    let _e524 = hex_rot_v(_e521.cs3_, _e523);
                                    let _e525 = hex_a;
                                    let _e527 = uv_a_dy;
                                    let _e528 = hex_rot_v(_e525.cs3_, _e527);
                                    let _e529 = textureSampleGrad(albedo_tex, albedo_smp, _e519.uv3_, _e524, _e528);
                                    _c3_ = _e529;
                                    let _e531 = _c1_;
                                    let _e532 = _c2_;
                                    let _e533 = _c3_;
                                    let _e534 = _bw;
                                    let _e535 = hex_tile_weights(_e531, _e532, _e533, _e534);
                                    hex_w_a = _e535;
                                    let _e536 = _c1_;
                                    let _e537 = hex_w_a;
                                    let _e540 = _c2_;
                                    let _e541 = hex_w_a;
                                    let _e545 = _c3_;
                                    let _e546 = hex_w_a;
                                    t_1 = (((_e536 * _e537.x) + (_e540 * _e541.y)) + (_e545 * _e546.z));
                                }
                                if true {
                                    break;
                                }
                            }
                            let _e552 = hex_blend;
                            if (_e552 < 0.999f) {
                                {
                                    let _e555 = uv_a;
                                    let _e556 = uv_a_dx;
                                    let _e557 = uv_a_dy;
                                    let _e558 = textureSampleGrad(albedo_tex, albedo_smp, _e555, _e556, _e557);
                                    let _e559 = t_1;
                                    let _e560 = hex_blend;
                                    t_1 = mix(_e558, _e559, vec4(_e560));
                                }
                            }
                        }
                    } else {
                        {
                            let _e563 = uv_a;
                            let _e564 = uv_a_dx;
                            let _e565 = uv_a_dy;
                            let _e566 = textureSampleGrad(albedo_tex, albedo_smp, _e563, _e564, _e565);
                            t_1 = _e566;
                        }
                    }
                }
            } else {
                {
                    let _e567 = uv_a;
                    let _e568 = textureSample(albedo_tex, albedo_smp, _e567);
                    t_1 = _e568;
                }
            }
            let _e571 = flags;
            if ((kWorldPassMode != 2i) && ((_e571 & 12u) != 0u)) {
                {
                    let _e579 = v_uv0_1;
                    let _e580 = draw;
                    uv_b = (_e579 * _e580.tint.zw);
                    let _e585 = uv_b;
                    uv_b_saved = _e585;
                    let _e587 = hex_global;
                    if _e587 {
                        {
                            let _e588 = uv0_dx_quad;
                            let _e589 = draw;
                            uv_b_dx = (_e588 * _e589.tint.zw);
                            let _e594 = uv0_dy_quad;
                            let _e595 = draw;
                            uv_b_dy = (_e594 * _e595.tint.zw);
                            let _e600 = use_hex;
                            if _e600 {
                                {
                                    loop {
                                        {
                                            let _e602 = uv_b;
                                            let _e605 = hex_tile_setup(_e602, (&_bw_1));
                                            hex_b = _e605;
                                            let _e606 = hex_b;
                                            let _e608 = hex_b;
                                            let _e610 = uv_b_dx;
                                            let _e611 = hex_rot_v(_e608.cs1_, _e610);
                                            let _e612 = hex_b;
                                            let _e614 = uv_b_dy;
                                            let _e615 = hex_rot_v(_e612.cs1_, _e614);
                                            let _e616 = textureSampleGrad(layer_b_tex, layer_b_smp, _e606.uv1_, _e611, _e615);
                                            _c1_1 = _e616;
                                            let _e618 = hex_b;
                                            let _e620 = hex_b;
                                            let _e622 = uv_b_dx;
                                            let _e623 = hex_rot_v(_e620.cs2_, _e622);
                                            let _e624 = hex_b;
                                            let _e626 = uv_b_dy;
                                            let _e627 = hex_rot_v(_e624.cs2_, _e626);
                                            let _e628 = textureSampleGrad(layer_b_tex, layer_b_smp, _e618.uv2_, _e623, _e627);
                                            _c2_1 = _e628;
                                            let _e630 = hex_b;
                                            let _e632 = hex_b;
                                            let _e634 = uv_b_dx;
                                            let _e635 = hex_rot_v(_e632.cs3_, _e634);
                                            let _e636 = hex_b;
                                            let _e638 = uv_b_dy;
                                            let _e639 = hex_rot_v(_e636.cs3_, _e638);
                                            let _e640 = textureSampleGrad(layer_b_tex, layer_b_smp, _e630.uv3_, _e635, _e639);
                                            _c3_1 = _e640;
                                            let _e642 = _c1_1;
                                            let _e643 = _c2_1;
                                            let _e644 = _c3_1;
                                            let _e645 = _bw_1;
                                            let _e646 = hex_tile_weights(_e642, _e643, _e644, _e645);
                                            hex_w_b = _e646;
                                            let _e647 = _c1_1;
                                            let _e648 = hex_w_b;
                                            let _e651 = _c2_1;
                                            let _e652 = hex_w_b;
                                            let _e656 = _c3_1;
                                            let _e657 = hex_w_b;
                                            b_2 = (((_e647 * _e648.x) + (_e651 * _e652.y)) + (_e656 * _e657.z));
                                        }
                                        if true {
                                            break;
                                        }
                                    }
                                    let _e663 = hex_blend;
                                    if (_e663 < 0.999f) {
                                        {
                                            let _e666 = uv_b;
                                            let _e667 = uv_b_dx;
                                            let _e668 = uv_b_dy;
                                            let _e669 = textureSampleGrad(layer_b_tex, layer_b_smp, _e666, _e667, _e668);
                                            let _e670 = b_2;
                                            let _e671 = hex_blend;
                                            b_2 = mix(_e669, _e670, vec4(_e671));
                                        }
                                    }
                                }
                            } else {
                                {
                                    let _e674 = uv_b;
                                    let _e675 = uv_b_dx;
                                    let _e676 = uv_b_dy;
                                    let _e677 = textureSampleGrad(layer_b_tex, layer_b_smp, _e674, _e675, _e676);
                                    b_2 = _e677;
                                }
                            }
                        }
                    } else {
                        {
                            let _e678 = uv_b;
                            let _e679 = textureSample(layer_b_tex, layer_b_smp, _e678);
                            b_2 = _e679;
                        }
                    }
                    let _e680 = flags;
                    if ((_e680 & kFlagSplat) != 0u) {
                        {
                            let _e684 = v_uv1_1;
                            let _e685 = textureSample(splat_map_tex, splat_map_smp, _e684);
                            sp = _e685;
                            let _e687 = sp;
                            layer_b_w = clamp(_e687.x, 0f, 1f);
                            let _e692 = t_1;
                            let _e693 = b_2;
                            let _e694 = layer_b_w;
                            t_1 = mix(_e692, _e693, vec4(_e694));
                            let _e697 = flags;
                            if ((_e697 & kFlagLayerC) != 0u) {
                                {
                                    let _e701 = draw;
                                    tc = unpack2x16float(bitcast<u32>(_e701.params.w));
                                    let _e707 = tc;
                                    if (abs(_e707.x) < 0.0001f) {
                                        let _e713 = draw;
                                        tc.x = _e713.tint.z;
                                    }
                                    let _e716 = tc;
                                    if (abs(_e716.y) < 0.0001f) {
                                        let _e722 = draw;
                                        tc.y = _e722.tint.w;
                                    }
                                    let _e725 = v_uv0_1;
                                    let _e726 = tc;
                                    uv_c = (_e725 * _e726);
                                    let _e730 = hex_global;
                                    if _e730 {
                                        {
                                            let _e731 = uv0_dx_quad;
                                            let _e732 = tc;
                                            uv_c_dx = (_e731 * _e732);
                                            let _e735 = uv0_dy_quad;
                                            let _e736 = tc;
                                            uv_c_dy = (_e735 * _e736);
                                            let _e739 = use_hex;
                                            if _e739 {
                                                {
                                                    loop {
                                                        {
                                                            loop {
                                                                {
                                                                    let _e743 = uv_c;
                                                                    let _e746 = hex_tile_setup(_e743, (&_bw_2));
                                                                    _hs = _e746;
                                                                    let _e747 = _hs;
                                                                    let _e749 = _hs;
                                                                    let _e751 = uv_c_dx;
                                                                    let _e752 = hex_rot_v(_e749.cs1_, _e751);
                                                                    let _e753 = _hs;
                                                                    let _e755 = uv_c_dy;
                                                                    let _e756 = hex_rot_v(_e753.cs1_, _e755);
                                                                    let _e757 = textureSampleGrad(layer_c_tex, layer_c_smp, _e747.uv1_, _e752, _e756);
                                                                    _c1_2 = _e757;
                                                                    let _e759 = _hs;
                                                                    let _e761 = _hs;
                                                                    let _e763 = uv_c_dx;
                                                                    let _e764 = hex_rot_v(_e761.cs2_, _e763);
                                                                    let _e765 = _hs;
                                                                    let _e767 = uv_c_dy;
                                                                    let _e768 = hex_rot_v(_e765.cs2_, _e767);
                                                                    let _e769 = textureSampleGrad(layer_c_tex, layer_c_smp, _e759.uv2_, _e764, _e768);
                                                                    _c2_2 = _e769;
                                                                    let _e771 = _hs;
                                                                    let _e773 = _hs;
                                                                    let _e775 = uv_c_dx;
                                                                    let _e776 = hex_rot_v(_e773.cs3_, _e775);
                                                                    let _e777 = _hs;
                                                                    let _e779 = uv_c_dy;
                                                                    let _e780 = hex_rot_v(_e777.cs3_, _e779);
                                                                    let _e781 = textureSampleGrad(layer_c_tex, layer_c_smp, _e771.uv3_, _e776, _e780);
                                                                    _c3_2 = _e781;
                                                                    let _e783 = _c1_2;
                                                                    let _e784 = _c2_2;
                                                                    let _e785 = _c3_2;
                                                                    let _e786 = _bw_2;
                                                                    let _e787 = hex_tile_weights(_e783, _e784, _e785, _e786);
                                                                    _hw = _e787;
                                                                    let _e788 = _c1_2;
                                                                    let _e789 = _hw;
                                                                    let _e792 = _c2_2;
                                                                    let _e793 = _hw;
                                                                    let _e797 = _c3_2;
                                                                    let _e798 = _hw;
                                                                    c_11 = (((_e788 * _e789.x) + (_e792 * _e793.y)) + (_e797 * _e798.z));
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
                                                    let _e806 = hex_blend;
                                                    if (_e806 < 0.999f) {
                                                        {
                                                            let _e809 = uv_c;
                                                            let _e810 = uv_c_dx;
                                                            let _e811 = uv_c_dy;
                                                            let _e812 = textureSampleGrad(layer_c_tex, layer_c_smp, _e809, _e810, _e811);
                                                            let _e813 = c_11;
                                                            let _e814 = hex_blend;
                                                            c_11 = mix(_e812, _e813, vec4(_e814));
                                                        }
                                                    }
                                                }
                                            } else {
                                                {
                                                    let _e817 = uv_c;
                                                    let _e818 = uv_c_dx;
                                                    let _e819 = uv_c_dy;
                                                    let _e820 = textureSampleGrad(layer_c_tex, layer_c_smp, _e817, _e818, _e819);
                                                    c_11 = _e820;
                                                }
                                            }
                                        }
                                    } else {
                                        {
                                            let _e821 = uv_c;
                                            let _e822 = textureSample(layer_c_tex, layer_c_smp, _e821);
                                            c_11 = _e822;
                                        }
                                    }
                                    let _e823 = sp;
                                    let _e825 = c_11;
                                    wc = clamp((_e823.y * _e825.w), 0f, 1f);
                                    let _e832 = wc;
                                    layer_c_w = _e832;
                                    let _e833 = t_1;
                                    let _e834 = c_11;
                                    let _e835 = wc;
                                    t_1 = mix(_e833, _e834, vec4(_e835));
                                }
                            }
                        }
                    } else {
                        {
                            let _e842 = eye_dist;
                            let _e847 = flags;
                            let _e852 = flags;
                            if (((!(kEnvProbe) && (!(kMobileFast) || (_e842 < 50f))) && ((_e847 & kFlagRoad) != 0u)) && ((_e852 & kFlagRoadNoise) != 0u)) {
                                {
                                    let _e857 = v_uv0_1;
                                    let _e860 = textureSample(splat_map_tex, splat_map_smp, (_e857 * 0.5f));
                                    road_noise_luma = dot(_e860.xyz, vec3<f32>(0.299f, 0.587f, 0.114f));
                                    let _e867 = road_noise_luma;
                                    noise_edge = ((_e867 - 0.5f) * 0.3f);
                                }
                            }
                            let _e872 = v_colour_1;
                            raw_b = clamp(_e872.x, 0f, 1f);
                            let _e880 = raw_b;
                            let _e885 = raw_b;
                            edge_mask_b = (smoothstep(0f, 0.12f, _e880) * (1f - smoothstep(0.88f, 1f, _e885)));
                            let _e890 = raw_b;
                            let _e891 = noise_edge;
                            let _e892 = edge_mask_b;
                            layer_b_w = clamp((_e890 + (_e891 * _e892)), 0f, 1f);
                            let _e898 = t_1;
                            let _e899 = b_2;
                            let _e900 = layer_b_w;
                            t_1 = mix(_e898, _e899, vec4(_e900));
                            let _e903 = flags;
                            if ((_e903 & kFlagLayerC) != 0u) {
                                {
                                    let _e907 = draw;
                                    tc_1 = unpack2x16float(bitcast<u32>(_e907.params.w));
                                    let _e913 = tc_1;
                                    if (abs(_e913.x) < 0.0001f) {
                                        let _e919 = draw;
                                        tc_1.x = _e919.tint.z;
                                    }
                                    let _e922 = tc_1;
                                    if (abs(_e922.y) < 0.0001f) {
                                        let _e928 = draw;
                                        tc_1.y = _e928.tint.w;
                                    }
                                    let _e931 = v_uv0_1;
                                    let _e932 = tc_1;
                                    uv_c_1 = (_e931 * _e932);
                                    let _e936 = hex_global;
                                    if _e936 {
                                        {
                                            let _e937 = uv0_dx_quad;
                                            let _e938 = tc_1;
                                            uv_c_dx_1 = (_e937 * _e938);
                                            let _e941 = uv0_dy_quad;
                                            let _e942 = tc_1;
                                            uv_c_dy_1 = (_e941 * _e942);
                                            let _e945 = use_hex;
                                            if _e945 {
                                                {
                                                    loop {
                                                        {
                                                            loop {
                                                                {
                                                                    let _e949 = uv_c_1;
                                                                    let _e952 = hex_tile_setup(_e949, (&_bw_3));
                                                                    _hs_1 = _e952;
                                                                    let _e953 = _hs_1;
                                                                    let _e955 = _hs_1;
                                                                    let _e957 = uv_c_dx_1;
                                                                    let _e958 = hex_rot_v(_e955.cs1_, _e957);
                                                                    let _e959 = _hs_1;
                                                                    let _e961 = uv_c_dy_1;
                                                                    let _e962 = hex_rot_v(_e959.cs1_, _e961);
                                                                    let _e963 = textureSampleGrad(layer_c_tex, layer_c_smp, _e953.uv1_, _e958, _e962);
                                                                    _c1_3 = _e963;
                                                                    let _e965 = _hs_1;
                                                                    let _e967 = _hs_1;
                                                                    let _e969 = uv_c_dx_1;
                                                                    let _e970 = hex_rot_v(_e967.cs2_, _e969);
                                                                    let _e971 = _hs_1;
                                                                    let _e973 = uv_c_dy_1;
                                                                    let _e974 = hex_rot_v(_e971.cs2_, _e973);
                                                                    let _e975 = textureSampleGrad(layer_c_tex, layer_c_smp, _e965.uv2_, _e970, _e974);
                                                                    _c2_3 = _e975;
                                                                    let _e977 = _hs_1;
                                                                    let _e979 = _hs_1;
                                                                    let _e981 = uv_c_dx_1;
                                                                    let _e982 = hex_rot_v(_e979.cs3_, _e981);
                                                                    let _e983 = _hs_1;
                                                                    let _e985 = uv_c_dy_1;
                                                                    let _e986 = hex_rot_v(_e983.cs3_, _e985);
                                                                    let _e987 = textureSampleGrad(layer_c_tex, layer_c_smp, _e977.uv3_, _e982, _e986);
                                                                    _c3_3 = _e987;
                                                                    let _e989 = _c1_3;
                                                                    let _e990 = _c2_3;
                                                                    let _e991 = _c3_3;
                                                                    let _e992 = _bw_3;
                                                                    let _e993 = hex_tile_weights(_e989, _e990, _e991, _e992);
                                                                    _hw_1 = _e993;
                                                                    let _e994 = _c1_3;
                                                                    let _e995 = _hw_1;
                                                                    let _e998 = _c2_3;
                                                                    let _e999 = _hw_1;
                                                                    let _e1003 = _c3_3;
                                                                    let _e1004 = _hw_1;
                                                                    c_12 = (((_e994 * _e995.x) + (_e998 * _e999.y)) + (_e1003 * _e1004.z));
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
                                                    let _e1012 = hex_blend;
                                                    if (_e1012 < 0.999f) {
                                                        {
                                                            let _e1015 = uv_c_1;
                                                            let _e1016 = uv_c_dx_1;
                                                            let _e1017 = uv_c_dy_1;
                                                            let _e1018 = textureSampleGrad(layer_c_tex, layer_c_smp, _e1015, _e1016, _e1017);
                                                            let _e1019 = c_12;
                                                            let _e1020 = hex_blend;
                                                            c_12 = mix(_e1018, _e1019, vec4(_e1020));
                                                        }
                                                    }
                                                }
                                            } else {
                                                {
                                                    let _e1023 = uv_c_1;
                                                    let _e1024 = uv_c_dx_1;
                                                    let _e1025 = uv_c_dy_1;
                                                    let _e1026 = textureSampleGrad(layer_c_tex, layer_c_smp, _e1023, _e1024, _e1025);
                                                    c_12 = _e1026;
                                                }
                                            }
                                        }
                                    } else {
                                        {
                                            let _e1027 = uv_c_1;
                                            let _e1028 = textureSample(layer_c_tex, layer_c_smp, _e1027);
                                            c_12 = _e1028;
                                        }
                                    }
                                    let _e1029 = v_colour_1;
                                    raw_c = clamp(_e1029.y, 0f, 1f);
                                    let _e1037 = raw_c;
                                    let _e1042 = raw_c;
                                    edge_mask_c = (smoothstep(0f, 0.12f, _e1037) * (1f - smoothstep(0.88f, 1f, _e1042)));
                                    let _e1047 = raw_c;
                                    let _e1048 = noise_edge;
                                    let _e1049 = edge_mask_c;
                                    layer_c_w = clamp((_e1047 + (_e1048 * _e1049)), 0f, 1f);
                                    let _e1055 = t_1;
                                    let _e1056 = c_12;
                                    let _e1057 = layer_c_w;
                                    t_1 = mix(_e1055, _e1056, vec4(_e1057));
                                }
                            }
                        }
                    }
                }
            }
            let _e1064 = flags;
            if (((kWorldPassMode != 2i) && !(kEnvProbe)) && ((_e1064 & kFlagRoad) != 0u)) {
                {
                    let _e1069 = flags;
                    let _e1074 = eye_dist;
                    if (((_e1069 & kFlagRoadNoise) != 0u) && (!(kMobileFast) || (_e1074 < 50f))) {
                        {
                            let _e1079 = road_noise_luma;
                            if (_e1079 >= 0f) {
                                let _e1082 = road_noise_luma;
                                local_28 = _e1082;
                            } else {
                                let _e1083 = v_uv0_1;
                                let _e1086 = textureSample(splat_map_tex, splat_map_smp, (_e1083 * 0.5f));
                                local_28 = dot(_e1086.xyz, vec3<f32>(0.299f, 0.587f, 0.114f));
                            }
                            let _e1094 = local_28;
                            rn_spec = _e1094;
                            let _e1096 = road_spec_mod;
                            let _e1099 = rn_spec;
                            road_spec_mod = (_e1096 * mix(0.88f, 1.12f, _e1099));
                        }
                    }
                    let _e1102 = flags;
                    let _e1107 = eye_dist;
                    if (((_e1102 & kFlagRoadModulate) != 0u) && (!(kMobileFast) || (_e1107 < 85f))) {
                        {
                            let _e1112 = v_uv1_1;
                            let _e1113 = textureSample(spec_map_tex, spec_map_smp, _e1112);
                            r_mod = _e1113.xyz;
                            let _e1116 = t_1;
                            let _e1118 = t_1;
                            let _e1124 = r_mod;
                            let _e1131 = (_e1118.xyz * clamp(mix(vec3(0.82f), vec3(1.16f), _e1124), vec3(0.75f), vec3(1.22f)));
                            t_1.x = _e1131.x;
                            t_1.y = _e1131.y;
                            t_1.z = _e1131.z;
                            let _e1138 = road_spec_mod;
                            let _e1141 = r_mod;
                            road_spec_mod = (_e1138 * mix(0.86f, 1.14f, dot(_e1141, vec3(0.3333f))));
                        }
                    }
                }
            }
            let _e1147 = flags;
            if ((_e1147 & kFlagVertexLit) != 0u) {
                {
                    let _e1151 = v_colour_1;
                    vc = max(_e1151.xyz, vec3(0f));
                    let _e1157 = t_1;
                    let _e1159 = t_1;
                    if kMobileFast {
                        let _e1161 = vc;
                        let _e1162 = vc;
                        local_29 = (_e1161 * _e1162);
                    } else {
                        let _e1164 = vc;
                        local_29 = pow(_e1164, vec3(2.2f));
                    }
                    let _e1169 = local_29;
                    let _e1170 = (_e1159.xyz * _e1169);
                    t_1.x = _e1170.x;
                    t_1.y = _e1170.y;
                    t_1.z = _e1170.z;
                }
            }
        }
    } else {
        let _e1177 = flags;
        if ((_e1177 & kFlagVertexLit) != 0u) {
            {
                let _e1181 = v_colour_1;
                vc_1 = max(_e1181.xyz, vec3(0f));
                if kMobileFast {
                    let _e1187 = vc_1;
                    let _e1188 = vc_1;
                    local_30 = (_e1187 * _e1188);
                } else {
                    let _e1190 = vc_1;
                    local_30 = pow(_e1190, vec3(2.2f));
                }
                let _e1195 = local_30;
                let _e1196 = draw;
                let _e1199 = (_e1195 * _e1196.tint.xyz);
                let _e1200 = v_colour_1;
                t_1 = vec4<f32>(_e1199.x, _e1199.y, _e1199.z, _e1200.w);
            }
        } else {
            {
                let _e1206 = draw;
                let _e1208 = _e1206.tint.xyz;
                t_1 = vec4<f32>(_e1208.x, _e1208.y, _e1208.z, 1f);
            }
        }
    }
    let _e1214 = n_geom;
    n_14 = _e1214;
    let _e1221 = flags;
    let _e1226 = flags;
    let _e1231 = flags;
    let _e1239 = flags;
    if (((((!(kEnvProbe) && !(kMobileFast)) && ((_e1221 & kFlagNormalMap) != 0u)) && ((_e1226 & kFlagBillboard) == 0u)) && ((_e1231 & 12u) != 0u)) && ((_e1239 & kFlagRoadModulate) == 0u)) {
        {
            let _e1244 = flags;
            let _e1251 = flags;
            explicit_norm_b = (((_e1244 & 1081344u) == 0u) && ((_e1251 & kFlagWaterNormalB) != 0u));
            let _e1257 = explicit_norm_b;
            if _e1257 {
                {
                    spec_slot_is_norm_b = true;
                }
            } else {
                let _e1259 = flags;
                if ((_e1259 & kFlagSpecMap) != 0u) {
                    {
                        let _e1266 = textureSampleLevel(spec_map_tex, spec_map_smp, vec2(0.5f), 10f);
                        sp_avg = _e1266;
                        let _e1268 = sp_avg;
                        let _e1272 = sp_avg;
                        let _e1277 = sp_avg;
                        let _e1285 = sp_avg;
                        if ((((_e1268.z < 0.001f) && (_e1272.w > 0.995f)) && (abs((_e1277.x - 0.5f)) < 0.2f)) && (abs((_e1285.y - 0.5f)) < 0.2f)) {
                            {
                                spec_slot_is_norm_b = true;
                            }
                        }
                    }
                }
            }
        }
    }
    let _e1295 = flags;
    let _e1300 = flags;
    let _e1305 = draw;
    if (((!(kEnvProbe) && ((_e1295 & kFlagNormalMap) != 0u)) && ((_e1300 & kFlagBillboard) == 0u)) && (_e1305.params.z < 0.5f)) {
        {
            if kMobileFast {
                let _e1311 = flags;
                if ((_e1311 & kFlagRoad) != 0u) {
                    local_31 = 24f;
                } else {
                    local_31 = 22f;
                }
                let _e1318 = local_31;
                local_33 = _e1318;
            } else {
                let _e1319 = flags;
                if ((_e1319 & kFlagRoad) != 0u) {
                    local_32 = 95f;
                } else {
                    local_32 = 75f;
                }
                let _e1326 = local_32;
                local_33 = _e1326;
            }
            let _e1328 = local_33;
            nm_near = _e1328;
            if kMobileFast {
                let _e1330 = flags;
                if ((_e1330 & kFlagRoad) != 0u) {
                    local_34 = 44f;
                } else {
                    local_34 = 40f;
                }
                let _e1337 = local_34;
                local_36 = _e1337;
            } else {
                let _e1338 = flags;
                if ((_e1338 & kFlagRoad) != 0u) {
                    local_35 = 165f;
                } else {
                    local_35 = 130f;
                }
                let _e1345 = local_35;
                local_36 = _e1345;
            }
            let _e1347 = local_36;
            nm_far = _e1347;
            let _e1350 = nm_near;
            let _e1351 = nm_far;
            let _e1352 = eye_dist;
            fade_nm = (1f - smoothstep(_e1350, _e1351, _e1352));
            let _e1356 = fade_nm;
            if (_e1356 > 0.001f) {
                {
                    let _e1364 = frame;
                    hex_global_nm = (((kEnableHexTiling && (kWorldPassMode != 2i)) && !(kMobileFast)) && (_e1364.shadow_bias.z > 0.5f));
                    let _e1371 = v_uv0_1;
                    let _e1372 = draw;
                    nm_uv = (_e1371 * _e1372.tint.xy);
                    if kMobileFast {
                        let _e1377 = v_position_1;
                        let _e1378 = dpdx(_e1377);
                        local_37 = _e1378;
                    } else {
                        let _e1379 = dp1_quad;
                        local_37 = _e1379;
                    }
                    let _e1381 = local_37;
                    nm_dp1_ = _e1381;
                    if kMobileFast {
                        let _e1383 = v_position_1;
                        let _e1384 = dpdy(_e1383);
                        local_38 = _e1384;
                    } else {
                        let _e1385 = dp2_quad;
                        local_38 = _e1385;
                    }
                    let _e1387 = local_38;
                    nm_dp2_ = _e1387;
                    if kMobileFast {
                        let _e1389 = v_uv0_1;
                        let _e1390 = dpdx(_e1389);
                        local_39 = _e1390;
                    } else {
                        let _e1391 = uv0_dx_quad;
                        local_39 = _e1391;
                    }
                    let _e1393 = local_39;
                    let _e1394 = draw;
                    nm_dx = (_e1393 * _e1394.tint.xy);
                    if kMobileFast {
                        let _e1399 = v_uv0_1;
                        let _e1400 = dpdy(_e1399);
                        local_40 = _e1400;
                    } else {
                        let _e1401 = uv0_dy_quad;
                        local_40 = _e1401;
                    }
                    let _e1403 = local_40;
                    let _e1404 = draw;
                    nm_dy = (_e1403 * _e1404.tint.xy);
                    let _e1410 = hex_global_nm;
                    if _e1410 {
                        {
                            let _e1411 = use_hex;
                            if _e1411 {
                                {
                                    loop {
                                        {
                                            let _e1412 = hex_a;
                                            let _e1414 = hex_a;
                                            let _e1416 = hex_a;
                                            let _e1418 = nm_dx;
                                            let _e1419 = hex_rot_v(_e1416.cs1_, _e1418);
                                            let _e1420 = hex_a;
                                            let _e1422 = nm_dy;
                                            let _e1423 = hex_rot_v(_e1420.cs1_, _e1422);
                                            let _e1424 = textureSampleGrad(normal_map_tex, normal_map_smp, _e1414.uv1_, _e1419, _e1423);
                                            let _e1431 = hex_rot_t(_e1412.cs1_, ((_e1424.xy * 2f) - vec2(1f)));
                                            _n1_ = _e1431;
                                            let _e1433 = hex_a;
                                            let _e1435 = hex_a;
                                            let _e1437 = hex_a;
                                            let _e1439 = nm_dx;
                                            let _e1440 = hex_rot_v(_e1437.cs2_, _e1439);
                                            let _e1441 = hex_a;
                                            let _e1443 = nm_dy;
                                            let _e1444 = hex_rot_v(_e1441.cs2_, _e1443);
                                            let _e1445 = textureSampleGrad(normal_map_tex, normal_map_smp, _e1435.uv2_, _e1440, _e1444);
                                            let _e1452 = hex_rot_t(_e1433.cs2_, ((_e1445.xy * 2f) - vec2(1f)));
                                            _n2_ = _e1452;
                                            let _e1454 = hex_a;
                                            let _e1456 = hex_a;
                                            let _e1458 = hex_a;
                                            let _e1460 = nm_dx;
                                            let _e1461 = hex_rot_v(_e1458.cs3_, _e1460);
                                            let _e1462 = hex_a;
                                            let _e1464 = nm_dy;
                                            let _e1465 = hex_rot_v(_e1462.cs3_, _e1464);
                                            let _e1466 = textureSampleGrad(normal_map_tex, normal_map_smp, _e1456.uv3_, _e1461, _e1465);
                                            let _e1473 = hex_rot_t(_e1454.cs3_, ((_e1466.xy * 2f) - vec2(1f)));
                                            _n3_ = _e1473;
                                            let _e1475 = _n1_;
                                            let _e1476 = hex_w_a;
                                            let _e1479 = _n2_;
                                            let _e1480 = hex_w_a;
                                            let _e1484 = _n3_;
                                            let _e1485 = hex_w_a;
                                            nm_dxy = (((_e1475 * _e1476.x) + (_e1479 * _e1480.y)) + (_e1484 * _e1485.z));
                                        }
                                        if true {
                                            break;
                                        }
                                    }
                                    let _e1491 = hex_blend;
                                    if (_e1491 < 0.999f) {
                                        {
                                            let _e1494 = nm_uv;
                                            let _e1495 = nm_dx;
                                            let _e1496 = nm_dy;
                                            let _e1497 = textureSampleGrad(normal_map_tex, normal_map_smp, _e1494, _e1495, _e1496);
                                            let _e1504 = nm_dxy;
                                            let _e1505 = hex_blend;
                                            nm_dxy = mix(((_e1497.xy * 2f) - vec2(1f)), _e1504, vec2(_e1505));
                                        }
                                    }
                                }
                            } else {
                                {
                                    let _e1508 = nm_uv;
                                    let _e1509 = nm_dx;
                                    let _e1510 = nm_dy;
                                    let _e1511 = textureSampleGrad(normal_map_tex, normal_map_smp, _e1508, _e1509, _e1510);
                                    nm_dxy = ((_e1511.xy * 2f) - vec2(1f));
                                }
                            }
                        }
                    } else {
                        {
                            if kMobileFast {
                                let _e1518 = nm_uv;
                                let _e1519 = textureSample(normal_map_tex, normal_map_smp, _e1518);
                                local_41 = _e1519.xy;
                            } else {
                                let _e1521 = nm_uv;
                                let _e1522 = nm_dx;
                                let _e1523 = nm_dy;
                                let _e1524 = textureSampleGrad(normal_map_tex, normal_map_smp, _e1521, _e1522, _e1523);
                                local_41 = _e1524.xy;
                            }
                            let _e1527 = local_41;
                            nm_dxy = ((_e1527 * 2f) - vec2(1f));
                        }
                    }
                    let _e1533 = n_geom;
                    let _e1534 = nm_dp1_;
                    let _e1535 = nm_dp2_;
                    let _e1536 = nm_dx;
                    let _e1537 = nm_dy;
                    let _e1538 = nm_dxy;
                    let _e1539 = perturb_normal_dxy_dp_duv(_e1533, _e1534, _e1535, _e1536, _e1537, _e1538);
                    np = _e1539;
                    let _e1543 = spec_slot_is_norm_b;
                    let _e1544 = layer_b_w;
                    if (_e1543 && (_e1544 > 0.01f)) {
                        {
                            let _e1548 = uv0_dx_quad;
                            let _e1549 = draw;
                            sb_dx = (_e1548 * _e1549.tint.zw);
                            let _e1554 = uv0_dy_quad;
                            let _e1555 = draw;
                            sb_dy = (_e1554 * _e1555.tint.zw);
                            let _e1561 = hex_global_nm;
                            let _e1562 = use_hex;
                            if (_e1561 && _e1562) {
                                {
                                    loop {
                                        {
                                            let _e1564 = hex_b;
                                            let _e1566 = hex_b;
                                            let _e1568 = hex_b;
                                            let _e1570 = sb_dx;
                                            let _e1571 = hex_rot_v(_e1568.cs1_, _e1570);
                                            let _e1572 = hex_b;
                                            let _e1574 = sb_dy;
                                            let _e1575 = hex_rot_v(_e1572.cs1_, _e1574);
                                            let _e1576 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1566.uv1_, _e1571, _e1575);
                                            let _e1583 = hex_rot_t(_e1564.cs1_, ((_e1576.xy * 2f) - vec2(1f)));
                                            _n1_1 = _e1583;
                                            let _e1585 = hex_b;
                                            let _e1587 = hex_b;
                                            let _e1589 = hex_b;
                                            let _e1591 = sb_dx;
                                            let _e1592 = hex_rot_v(_e1589.cs2_, _e1591);
                                            let _e1593 = hex_b;
                                            let _e1595 = sb_dy;
                                            let _e1596 = hex_rot_v(_e1593.cs2_, _e1595);
                                            let _e1597 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1587.uv2_, _e1592, _e1596);
                                            let _e1604 = hex_rot_t(_e1585.cs2_, ((_e1597.xy * 2f) - vec2(1f)));
                                            _n2_1 = _e1604;
                                            let _e1606 = hex_b;
                                            let _e1608 = hex_b;
                                            let _e1610 = hex_b;
                                            let _e1612 = sb_dx;
                                            let _e1613 = hex_rot_v(_e1610.cs3_, _e1612);
                                            let _e1614 = hex_b;
                                            let _e1616 = sb_dy;
                                            let _e1617 = hex_rot_v(_e1614.cs3_, _e1616);
                                            let _e1618 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1608.uv3_, _e1613, _e1617);
                                            let _e1625 = hex_rot_t(_e1606.cs3_, ((_e1618.xy * 2f) - vec2(1f)));
                                            _n3_1 = _e1625;
                                            let _e1627 = _n1_1;
                                            let _e1628 = hex_w_b;
                                            let _e1631 = _n2_1;
                                            let _e1632 = hex_w_b;
                                            let _e1636 = _n3_1;
                                            let _e1637 = hex_w_b;
                                            nm_b_dxy = (((_e1627 * _e1628.x) + (_e1631 * _e1632.y)) + (_e1636 * _e1637.z));
                                        }
                                        if true {
                                            break;
                                        }
                                    }
                                    let _e1643 = hex_blend;
                                    if (_e1643 < 0.999f) {
                                        {
                                            let _e1646 = uv_b_saved;
                                            let _e1647 = sb_dx;
                                            let _e1648 = sb_dy;
                                            let _e1649 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1646, _e1647, _e1648);
                                            let _e1656 = nm_b_dxy;
                                            let _e1657 = hex_blend;
                                            nm_b_dxy = mix(((_e1649.xy * 2f) - vec2(1f)), _e1656, vec2(_e1657));
                                        }
                                    }
                                }
                            } else {
                                {
                                    let _e1660 = uv_b_saved;
                                    let _e1661 = sb_dx;
                                    let _e1662 = sb_dy;
                                    let _e1663 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1660, _e1661, _e1662);
                                    nm_b_dxy = ((_e1663.xy * 2f) - vec2(1f));
                                }
                            }
                            let _e1670 = n_geom;
                            let _e1671 = dp1_quad;
                            let _e1672 = dp2_quad;
                            let _e1673 = sb_dx;
                            let _e1674 = sb_dy;
                            let _e1675 = nm_b_dxy;
                            let _e1676 = perturb_normal_dxy_dp_duv(_e1670, _e1671, _e1672, _e1673, _e1674, _e1675);
                            np_b = _e1676;
                            let _e1678 = np;
                            np_h0_ = _e1678;
                            let _e1680 = np_b;
                            np_h1_ = _e1680;
                            let _e1682 = np_h0_;
                            let _e1683 = np_h1_;
                            let _e1684 = layer_b_w;
                            np_m = mix(_e1682, _e1683, vec3(_e1684));
                            let _e1688 = np_m;
                            let _e1689 = np_m;
                            np_l2_ = dot(_e1688, _e1689);
                            let _e1692 = np_l2_;
                            if (_e1692 > 0.000001f) {
                                let _e1695 = np_m;
                                let _e1696 = np_l2_;
                                local_42 = vec3<f32>((_e1695 * inverseSqrt(_e1696)));
                            } else {
                                let _e1700 = n_geom;
                                local_42 = _e1700;
                            }
                            let _e1702 = local_42;
                            np = _e1702;
                        }
                    }
                    let _e1703 = spec_slot_is_norm_b;
                    let _e1705 = flags;
                    let _e1710 = layer_b_w;
                    let _e1713 = layer_c_w;
                    if ((!(_e1703) && ((_e1705 & kFlagRoad) != 0u)) && ((_e1710 > 0.01f) || (_e1713 > 0.01f))) {
                        {
                            let _e1718 = nm_strength;
                            let _e1721 = layer_b_w;
                            let _e1725 = layer_c_w;
                            nm_strength = (_e1718 * (mix(1f, 0.58f, _e1721) * mix(1f, 0.45f, _e1725)));
                        }
                    }
                    let _e1729 = n_geom;
                    n_h0_ = _e1729;
                    let _e1731 = np;
                    n_h1_ = _e1731;
                    let _e1733 = n_h0_;
                    let _e1734 = n_h1_;
                    let _e1735 = fade_nm;
                    let _e1736 = nm_strength;
                    n_m = mix(_e1733, _e1734, vec3((_e1735 * _e1736)));
                    let _e1741 = n_m;
                    let _e1742 = n_m;
                    n_l2_ = dot(_e1741, _e1742);
                    let _e1745 = n_l2_;
                    if (_e1745 > 0.000001f) {
                        let _e1748 = n_m;
                        let _e1749 = n_l2_;
                        local_43 = vec3<f32>((_e1748 * inverseSqrt(_e1749)));
                    } else {
                        let _e1753 = n_geom;
                        local_43 = _e1753;
                    }
                    let _e1755 = local_43;
                    n_14 = _e1755;
                }
            }
        }
    }
    let _e1759 = flags;
    let _e1764 = spec_slot_is_norm_b;
    let _e1767 = flags;
    let _e1772 = flags;
    let _e1780 = flags;
    has_real_spec = ((((!(kEnvProbe) && ((_e1759 & kFlagSpecMap) != 0u)) && !(_e1764)) && ((_e1767 & kFlagBillboard) == 0u)) && !(((kMobileFast && ((_e1772 & 12u) != 0u)) && ((_e1780 & kFlagNormalMap) != 0u))));
    let _e1788 = has_real_spec;
    if _e1788 {
        {
            let _e1789 = v_uv0_1;
            let _e1790 = draw;
            sp_uv = (_e1789 * _e1790.tint.xy);
            let _e1795 = uv0_dx_quad;
            let _e1796 = draw;
            sp_dx = (_e1795 * _e1796.tint.xy);
            let _e1801 = uv0_dy_quad;
            let _e1802 = draw;
            sp_dy = (_e1801 * _e1802.tint.xy);
            let _e1810 = frame;
            let _e1816 = use_hex;
            if (((kEnableHexTiling && !(kMobileFast)) && (_e1810.shadow_bias.z > 0.5f)) && _e1816) {
                {
                    loop {
                        {
                            let _e1818 = hex_a;
                            let _e1820 = hex_a;
                            let _e1822 = sp_dx;
                            let _e1823 = hex_rot_v(_e1820.cs1_, _e1822);
                            let _e1824 = hex_a;
                            let _e1826 = sp_dy;
                            let _e1827 = hex_rot_v(_e1824.cs1_, _e1826);
                            let _e1828 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1818.uv1_, _e1823, _e1827);
                            _s1_ = _e1828;
                            let _e1830 = hex_a;
                            let _e1832 = hex_a;
                            let _e1834 = sp_dx;
                            let _e1835 = hex_rot_v(_e1832.cs2_, _e1834);
                            let _e1836 = hex_a;
                            let _e1838 = sp_dy;
                            let _e1839 = hex_rot_v(_e1836.cs2_, _e1838);
                            let _e1840 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1830.uv2_, _e1835, _e1839);
                            _s2_ = _e1840;
                            let _e1842 = hex_a;
                            let _e1844 = hex_a;
                            let _e1846 = sp_dx;
                            let _e1847 = hex_rot_v(_e1844.cs3_, _e1846);
                            let _e1848 = hex_a;
                            let _e1850 = sp_dy;
                            let _e1851 = hex_rot_v(_e1848.cs3_, _e1850);
                            let _e1852 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1842.uv3_, _e1847, _e1851);
                            _s3_ = _e1852;
                            let _e1854 = _s1_;
                            let _e1855 = hex_w_a;
                            let _e1858 = _s2_;
                            let _e1859 = hex_w_a;
                            let _e1863 = _s3_;
                            let _e1864 = hex_w_a;
                            sp_sample = (((_e1854 * _e1855.x) + (_e1858 * _e1859.y)) + (_e1863 * _e1864.z));
                        }
                        if true {
                            break;
                        }
                    }
                    let _e1870 = hex_blend;
                    if (_e1870 < 0.999f) {
                        {
                            let _e1873 = sp_uv;
                            let _e1874 = sp_dx;
                            let _e1875 = sp_dy;
                            let _e1876 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1873, _e1874, _e1875);
                            let _e1877 = sp_sample;
                            let _e1878 = hex_blend;
                            sp_sample = mix(_e1876, _e1877, vec4(_e1878));
                        }
                    }
                }
            } else {
                {
                    if kMobileFast {
                        let _e1881 = sp_uv;
                        let _e1882 = textureSample(spec_map_tex, spec_map_smp, _e1881);
                        local_44 = _e1882;
                    } else {
                        let _e1883 = sp_uv;
                        let _e1884 = sp_dx;
                        let _e1885 = sp_dy;
                        let _e1886 = textureSampleGrad(spec_map_tex, spec_map_smp, _e1883, _e1884, _e1885);
                        local_44 = _e1886;
                    }
                    let _e1888 = local_44;
                    sp_sample = _e1888;
                }
            }
            let _e1889 = sp_sample;
            spec_mask = dot(_e1889.xyz, vec3(0.3333f));
        }
    }
    let _e1900 = flags;
    if ((_e1900 & 1097776u) == 0u) {
        {
            let _e1913 = draw;
            lmp = unpack2x16float(bitcast<u32>(_e1913.params.w));
            let _e1919 = lmp;
            let _e1924 = lmp;
            if ((_e1919.y < -0.01f) && (_e1924.y >= -4.5f)) {
                {
                    let _e1930 = lmp;
                    refl_strength = -(_e1930.y);
                    let _e1933 = flags;
                    let _e1937 = lmp;
                    let _e1942 = lmp;
                    if ((((_e1933 & kFlagLightMap) != 0u) && (_e1937.x > 0.01f)) && (_e1942.x <= 6f)) {
                        let _e1947 = lmp;
                        lm_scale = _e1947.x;
                    }
                }
            } else {
                let _e1949 = flags;
                let _e1953 = lmp;
                let _e1958 = lmp;
                if ((((_e1949 & kFlagLightMap) != 0u) && (_e1953.x > 0.01f)) && (_e1958.x <= 6f)) {
                    {
                        let _e1963 = lmp;
                        lm_scale = _e1963.x;
                        let _e1965 = lmp;
                        let _e1969 = lmp;
                        if ((_e1965.y >= 0f) && (_e1969.y <= 0.5f)) {
                            let _e1974 = lmp;
                            ao_floor = _e1974.y;
                        }
                    }
                }
            }
        }
    }
    let _e1978 = flags;
    let _e1982 = flags;
    if (((_e1978 & kFlagAoMap) != 0u) && ((_e1982 & kFlagBillboard) == 0u)) {
        {
            let _e1987 = ao_floor;
            let _e1989 = ao_floor;
            let _e1991 = v_uv2_1;
            let _e1992 = textureSample(ao_map_tex, ao_map_smp, _e1991);
            ao = (_e1987 + ((1f - _e1989) * _e1992.y));
        }
    }
    let _e1996 = n_14;
    let _e1997 = sun_8;
    ndl = max(dot(_e1996, _e1997), 0f);
    let _e2004 = flags;
    is_bb_shadow = ((_e2004 & kFlagBillboard) != 0u);
    let _e2009 = flags;
    let _e2013 = flags;
    is_flag_cloth = (((_e2009 & kFlagAnimFlag) != 0u) && ((_e2013 & kFlagGrass) == 0u));
    let _e2019 = is_bb_shadow;
    let _e2020 = flags;
    is_fol_soft = (_e2019 || ((_e2020 & kFlagAnimFlag) != 0u));
    let _e2026 = shadow_scale;
    let _e2029 = is_bb_shadow;
    let _e2030 = ndl;
    let _e2037 = eye_dist;
    if (((_e2026 > 0.001f) && (_e2029 || (_e2030 > 0f))) && ((!(kMobileFast) || kThreeCascades) || (_e2037 < 420f))) {
        {
            let _e2042 = is_flag_cloth;
            if _e2042 {
                let _e2043 = v_position_1;
                let _e2044 = up_10;
                let _e2048 = sun_8;
                local_45 = ((_e2043 + (_e2044 * 0.35f)) + (_e2048 * 0.25f));
            } else {
                let _e2052 = v_position_1;
                local_45 = _e2052;
            }
            let _e2054 = local_45;
            sh_pos = _e2054;
            let _e2056 = sh_pos;
            let _e2057 = is_bb_shadow;
            let _e2058 = is_flag_cloth;
            if (_e2057 || _e2058) {
                let _e2060 = up_10;
                local_46 = _e2060;
            } else {
                let _e2061 = n_geom;
                local_46 = _e2061;
            }
            let _e2063 = local_46;
            let _e2064 = is_bb_shadow;
            let _e2066 = is_flag_cloth;
            let _e2069 = blend_1;
            let _e2074 = blend_1;
            let _e2077 = is_bb_shadow;
            let _e2079 = is_flag_cloth;
            let _e2081 = eye_dist;
            let _e2086 = sun_shadow(_e2056, _e2063, ((!(_e2064) && !(_e2066)) && (_e2069 != kCoverage)), (((((kWorldPassMode == 2i) || (_e2074 == kCoverage)) || _e2077) || _e2079) || (kMobileFast && (_e2081 > 24f))));
            s_val = _e2086;
            let _e2088 = is_flag_cloth;
            if _e2088 {
                let _e2091 = s_val;
                local_48 = mix(0.62f, 1f, _e2091);
            } else {
                let _e2093 = is_fol_soft;
                if _e2093 {
                    let _e2096 = s_val;
                    local_47 = mix(0.38f, 1f, _e2096);
                } else {
                    let _e2098 = s_val;
                    local_47 = _e2098;
                }
                let _e2100 = local_47;
                local_48 = _e2100;
            }
            let _e2102 = local_48;
            raw_shade = _e2102;
        }
    }
    let _e2104 = raw_shade;
    let _e2105 = shadow_scale;
    shade = mix(1f, _e2104, _e2105);
    let _e2108 = frame;
    if (_e2108.sun_color.w >= 0f) {
        let _e2113 = frame;
        local_49 = max(_e2113.car_light_top.w, 0.01f);
    } else {
        local_49 = 1f;
    }
    let _e2120 = local_49;
    ibl_amb = _e2120;
    let _e2122 = flags;
    let _e2131 = flags;
    is_prop_pix = (((_e2122 & 896u) != 0u) && ((_e2131 & kFlagBillboard) == 0u));
    let _e2137 = is_fol_soft;
    let _e2138 = flags;
    let _e2143 = is_flag_cloth;
    is_veg_pix = ((_e2137 || ((_e2138 & kFlagGrass) != 0u)) && !(_e2143));
    let _e2147 = frame;
    if (_e2147.ground_color.w >= -0.5f) {
        local_50 = 1f;
    } else {
        local_50 = 0f;
    }
    let _e2156 = local_50;
    let _e2160 = up_10;
    let _e2161 = sun_8;
    let _e2166 = frame;
    day_bounce = ((_e2156 * smoothstep(-0.02f, 0.18f, dot(_e2160, _e2161))) * (1f - clamp(_e2166.sky_color.w, 0f, 1f)));
    let _e2175 = is_veg_pix;
    if _e2175 {
        local_52 = 1.38f;
    } else {
        let _e2177 = is_prop_pix;
        if _e2177 {
            local_51 = 1.28f;
        } else {
            local_51 = 1.22f;
        }
        let _e2181 = local_51;
        local_52 = _e2181;
    }
    let _e2183 = local_52;
    amb_day_gain = _e2183;
    let _e2185 = is_prop_pix;
    let _e2186 = is_veg_pix;
    if (_e2185 || _e2186) {
        let _e2189 = sky_col;
        let _e2192 = gnd_col;
        local_53 = ((0.72f * _e2189) + (0.28f * _e2192));
    } else {
        let _e2195 = gnd_col;
        let _e2196 = sky_col;
        let _e2199 = n_14;
        let _e2200 = up_10;
        local_53 = mix(_e2195, _e2196, vec3((0.5f + (0.5f * dot(_e2199, _e2200)))));
    }
    let _e2207 = local_53;
    let _e2209 = amb_day_gain;
    let _e2210 = day_bounce;
    hemi_amb = (_e2207 * mix(1f, _e2209, _e2210));
    let _e2214 = draw;
    let _e2217 = draw;
    emissive_force = clamp(((_e2214.params.z - floor((_e2217.params.z + 0.01f))) / 0.45f), 0f, 1f);
    let _e2230 = flags;
    has_lm = ((_e2230 & kFlagLightMap) != 0u);
    let _e2235 = flags;
    has_em = ((_e2235 & kFlagEmissiveMap) != 0u);
    let _e2243 = has_lm;
    if _e2243 {
        {
            let _e2244 = frame;
            let _e2247 = emissive_force;
            lm_gain = max(_e2244.sky_color.w, _e2247);
            let _e2250 = lm_gain;
            if (_e2250 > 0.002f) {
                {
                    let _e2253 = v_uv2_1;
                    let _e2254 = sample_light_map_clamp(_e2253);
                    let _e2256 = lm_gain;
                    let _e2257 = lm_scale;
                    lm_irrad = (_e2254.xyz * (_e2256 * _e2257));
                }
            }
        }
    }
    let _e2260 = blend_1;
    let _e2262 = flags;
    let _e2272 = flags;
    is_terrain_or_road = (((_e2260 == kOpaque) && ((_e2262 & 1048588u) != 0u)) && ((_e2272 & 229424u) == 0u));
    let _e2287 = is_terrain_or_road;
    let _e2288 = v_colour_1;
    if (_e2287 && (_e2288.w < 0.995f)) {
        let _e2293 = v_colour_1;
        let _e2295 = v_colour_1;
        local_54 = (_e2293.w * _e2295.w);
    } else {
        local_54 = 1f;
    }
    let _e2300 = local_54;
    vcol_a_dark = _e2300;
    let _e2302 = t_1;
    let _e2304 = vcol_a_dark;
    albedo_shaded = (_e2302.xyz * _e2304);
    let _e2307 = is_prop_pix;
    let _e2309 = is_fol_soft;
    let _e2312 = shadow_scale;
    if ((!(_e2307) && !(_e2309)) && (_e2312 > 0.001f)) {
        let _e2317 = shade;
        let _e2319 = shadow_scale;
        let _e2321 = shadow_ambient_tint(((1f - _e2317) * _e2319));
        local_55 = _e2321;
    } else {
        local_55 = vec3(1f);
    }
    let _e2325 = local_55;
    sh_amb_mod = _e2325;
    let _e2327 = is_veg_pix;
    if _e2327 {
        let _e2328 = ndl;
        let _e2329 = n_14;
        let _e2330 = sun_8;
        local_56 = mix(_e2328, clamp(((dot(_e2329, _e2330) * 0.55f) + 0.45f), 0f, 1f), 0.65f);
    } else {
        let _e2341 = ndl;
        local_56 = _e2341;
    }
    let _e2343 = local_56;
    ndl_eff = _e2343;
    let _e2345 = sun_col;
    let _e2348 = day_bounce;
    let _e2351 = ndl_eff;
    let _e2353 = shade;
    let _e2355 = hemi_amb;
    let _e2356 = sh_amb_mod;
    let _e2359 = ao;
    let _e2361 = lm_irrad;
    light = ((((((_e2345 * mix(1f, 1.18f, _e2348)) * _e2351) * _e2353) + (_e2355 * _e2356)) * _e2359) + _e2361);
    let _e2364 = albedo_shaded;
    let _e2365 = light;
    let _e2367 = draw;
    colour_4 = ((_e2364 * _e2365) * _e2367.up.w);
    let _e2380 = flags;
    let _e2385 = flags;
    is_road_pix = (((kWorldPassMode != 2i) && ((_e2380 & kFlagRoad) != 0u)) && ((_e2385 & kFlagBillboard) == 0u));
    let _e2391 = is_road_pix;
    if _e2391 {
        {
            let _e2393 = t_1;
            inv_b = (1f / max(_e2393.z, 0.02f));
            let _e2399 = t_1;
            let _e2401 = inv_b;
            rb_ratio = (_e2399.x * _e2401);
            let _e2404 = t_1;
            let _e2406 = inv_b;
            gb_ratio = (_e2404.y * _e2406);
            let _e2409 = t_1;
            let _e2411 = t_1;
            rg_ratio = (_e2409.x / max(_e2411.y, 0.02f));
            let _e2419 = rb_ratio;
            let _e2423 = gb_ratio;
            let _e2429 = rg_ratio;
            ochre_mask = ((smoothstep(1.3f, 1.85f, _e2419) * smoothstep(1.1f, 1.42f, _e2423)) * (1f - smoothstep(1.75f, 2.35f, _e2429)));
            let _e2434 = has_real_spec;
            if _e2434 {
                let _e2435 = ochre_mask;
                local_57 = (_e2435 * 0.78f);
            } else {
                let _e2438 = ochre_mask;
                local_57 = _e2438;
            }
            let _e2440 = local_57;
            dirt_road = _e2440;
            let _e2444 = dirt_road;
            road_asphalt_w = (1f - (0.86f * _e2444));
            let _e2450 = layer_b_w;
            let _e2454 = layer_c_w;
            let _e2457 = road_asphalt_w;
            road_layer_spec = ((mix(1f, 0.4f, _e2450) * mix(1f, 0.26f, _e2454)) * _e2457);
            let _e2461 = layer_b_w;
            let _e2465 = layer_c_w;
            let _e2470 = dirt_road;
            road_layer_gloss = ((mix(1f, 0.34f, _e2461) * mix(1f, 0.22f, _e2465)) * mix(1f, 0.25f, _e2470));
            if kEnableSsr {
                let _e2475 = spec_mask;
                let _e2478 = road_spec_mod;
                let _e2480 = road_layer_spec;
                surf_gloss = clamp((((0.18f + (0.24f * _e2475)) * _e2478) * _e2480), 0.02f, 0.44f);
            }
            let _e2488 = up_10;
            let _e2489 = sun_8;
            let _e2493 = frame;
            road_day = (smoothstep(-0.04f, 0.16f, dot(_e2488, _e2489)) * (1f - clamp(_e2493.sky_color.w, 0f, 1f)));
            let _e2502 = road_day;
            if (_e2502 > 0.001f) {
                {
                    let _e2505 = n_14;
                    let _e2506 = view;
                    nv_road = clamp(dot(_e2505, _e2506), 0f, 1f);
                    let _e2512 = view;
                    let _e2514 = n_14;
                    road_refl_dir = reflect(-(_e2512), _e2514);
                    let _e2517 = road_refl_dir;
                    let _e2518 = sun_8;
                    rs_dot = max(dot(_e2517, _e2518), 0f);
                    let _e2523 = rs_dot;
                    let _e2524 = rs_dot;
                    rs2_ = (_e2523 * _e2524);
                    if kMobileFast {
                        let _e2527 = rs2_;
                        let _e2528 = rs2_;
                        local_58 = (_e2527 * _e2528);
                    } else {
                        let _e2530 = rs_dot;
                        local_58 = pow(_e2530, 4.5f);
                    }
                    let _e2534 = local_58;
                    road_sun_align = _e2534;
                    let _e2536 = gnd_col;
                    let _e2537 = sky_col;
                    let _e2541 = ibl_amb;
                    let _e2545 = frame;
                    let _e2551 = frame;
                    let _e2556 = sun_col;
                    let _e2560 = road_sun_align;
                    road_env_col = mix((((mix(_e2536, _e2537, vec3(0.58f)) * _e2541) * 1.05f) + (_e2545.fog_color.xyz * 0.2f)), max((_e2551.fog_scatter.xyz * 1.35f), (_e2556 * 0.85f)), vec3(_e2560));
                    let _e2565 = nv_road;
                    omv_rd = (1f - _e2565);
                    let _e2568 = omv_rd;
                    let _e2569 = omv_rd;
                    omv_rd2_ = (_e2568 * _e2569);
                    let _e2574 = omv_rd2_;
                    let _e2575 = omv_rd2_;
                    let _e2579 = road_layer_spec;
                    let _e2581 = road_spec_mod;
                    let _e2585 = shade;
                    let _e2588 = ao;
                    let _e2590 = road_day;
                    road_env_fres = ((((((0.02f + (0.13f * (_e2574 * _e2575))) * _e2579) * _e2581) * mix(0.2f, 1f, _e2585)) * _e2588) * _e2590);
                    let _e2593 = colour_4;
                    let _e2594 = road_env_col;
                    let _e2595 = road_env_fres;
                    let _e2597 = draw;
                    colour_4 = (_e2593 + ((_e2594 * _e2595) * _e2597.up.w));
                }
            }
        }
    }
    let _e2606 = refl_strength;
    let _e2610 = flags;
    if (((kWorldPassMode != 2i) && (_e2606 > 0.01f)) && ((_e2610 & kFlagBillboard) == 0u)) {
        {
            let _e2617 = spec_mask;
            refl_mask = mix(0.75f, 1f, sqrt(clamp(_e2617, 0f, 1f)));
            let _e2623 = is_road_pix;
            if (kEnableSsr && !(_e2623)) {
                let _e2628 = refl_mask;
                surf_gloss = clamp((0.32f + (0.36f * _e2628)), 0.3f, 0.68f);
            }
            let _e2634 = n_14;
            let _e2635 = view;
            nv_r = clamp(dot(_e2634, _e2635), 0f, 1f);
            let _e2641 = view;
            let _e2643 = n_14;
            r_dir = reflect(-(_e2641), _e2643);
            let _e2646 = r_dir;
            let _e2647 = up_10;
            r_up = dot(_e2646, _e2647);
            let _e2650 = r_up;
            if (_e2650 < 0.04f) {
                let _e2653 = r_dir;
                let _e2654 = up_10;
                let _e2656 = r_up;
                r_dir = normalize((_e2653 + (_e2654 * (0.04f - _e2656))));
            }
            let _e2663 = refl_strength;
            refl_mip = mix(2.5f, 1.2f, clamp((_e2663 * 0.45f), 0f, 1f));
            let _e2671 = frame;
            if (_e2671.shadow_far_bias.z > 0.5f) {
                let _e2676 = r_dir;
                let _e2677 = render_to_game_dir(_e2676);
                let _e2678 = refl_mip;
                let _e2679 = textureSampleLevel(environment_tex, environment_smp, _e2677, _e2678);
                let _e2682 = sanitize_hdr(_e2679.xyz, 32f);
                local_59 = _e2682;
            } else {
                let _e2683 = gnd_col;
                let _e2684 = sky_col;
                let _e2688 = r_dir;
                let _e2689 = up_10;
                let _e2694 = ibl_amb;
                local_59 = (mix(_e2683, _e2684, vec3(smoothstep(-0.08f, 0.35f, dot(_e2688, _e2689)))) * _e2694);
            }
            let _e2697 = local_59;
            env_refl = _e2697;
            let _e2699 = n_14;
            let _e2700 = up_10;
            up_fac = clamp(((dot(_e2699, _e2700) * 0.5f) + 0.5f), 0f, 1f);
            let _e2710 = gnd_col;
            let _e2711 = sky_col;
            let _e2714 = up_fac;
            let _e2719 = ibl_amb;
            bounce_floor = ((mix(_e2710, _e2711, vec3((0.25f + (0.55f * _e2714)))) * _e2719) * 0.72f);
            let _e2724 = env_refl;
            let _e2725 = bounce_floor;
            env_refl = max(_e2724, _e2725);
            let _e2728 = nv_r;
            omv_r = (1f - _e2728);
            let _e2733 = omv_r;
            let _e2734 = omv_r;
            let _e2736 = omv_r;
            let _e2740 = refl_mask;
            let _e2742 = refl_strength;
            fres_refl = (((0.15f + (0.65f * ((_e2733 * _e2734) * _e2736))) * _e2740) * clamp((_e2742 * 0.42f), 0.18f, 0.88f));
            let _e2750 = hemi_amb;
            let _e2753 = up_fac;
            let _e2757 = refl_mask;
            satin_sheen = ((_e2750 * (0.07f + (0.08f * _e2753))) * _e2757);
            let _e2760 = colour_4;
            let _e2761 = env_refl;
            let _e2762 = fres_refl;
            let _e2766 = shade;
            let _e2769 = satin_sheen;
            let _e2771 = ao;
            let _e2773 = draw;
            colour_4 = (_e2760 + (((((_e2761 * _e2762) * mix(0.62f, 1f, _e2766)) + _e2769) * _e2771) * _e2773.up.w));
        }
    }
    let _e2778 = ndl;
    let _e2781 = flags;
    if ((_e2778 > 0f) && ((_e2781 & kFlagBillboard) == 0u)) {
        {
            let _e2786 = n_14;
            n_hp = _e2786;
            let _e2788 = view;
            v_hp = _e2788;
            let _e2790 = sun_8;
            s_hp = _e2790;
            let _e2792 = v_hp;
            let _e2793 = s_hp;
            let _e2794 = safe_half_vec(_e2792, _e2793);
            h_v = _e2794;
            let _e2796 = n_hp;
            let _e2797 = v_hp;
            nv_s = clamp(dot(_e2796, _e2797), 0f, 1f);
            let _e2804 = nv_s;
            omv_s = (1f - _e2804);
            let _e2807 = omv_s;
            let _e2808 = omv_s;
            omv_s2_ = (_e2807 * _e2808);
            let _e2811 = is_road_pix;
            if _e2811 {
                {
                    let _e2816 = flags;
                    if ((_e2816 & 16400u) == 0u) {
                        {
                            let _e2823 = draw;
                            rp = unpack2x16float(bitcast<u32>(_e2823.params.w));
                            let _e2829 = rp;
                            let _e2833 = rp;
                            let _e2838 = rp;
                            let _e2843 = rp;
                            if ((((_e2829.x > 0.01f) && (_e2833.x <= 4f)) && (_e2838.y >= 4f)) && (_e2843.y <= 256f)) {
                                {
                                    let _e2848 = rp;
                                    road_spec_scale = _e2848.x;
                                    let _e2850 = rp;
                                    road_gloss = _e2850.y;
                                }
                            }
                        }
                    }
                    if kMobileFast {
                        local_60 = 48f;
                    } else {
                        local_60 = 96f;
                    }
                    let _e2855 = local_60;
                    let _e2857 = eye_dist;
                    aa_gloss_cap = mix(_e2855, 18f, clamp((_e2857 / 90f), 0f, 1f));
                    let _e2865 = road_gloss;
                    let _e2866 = road_layer_gloss;
                    let _e2870 = aa_gloss_cap;
                    eff_gloss = min(max((_e2865 * _e2866), 6f), _e2870);
                    if kMobileFast {
                        let _e2875 = omv_s2_;
                        let _e2876 = omv_s2_;
                        local_61 = (_e2875 * _e2876);
                    } else {
                        let _e2878 = omv_s;
                        local_61 = pow(_e2878, 3.5f);
                    }
                    let _e2882 = local_61;
                    fres_r = (0.05f + (0.42f * _e2882));
                    let _e2886 = n_hp;
                    let _e2887 = h_v;
                    nh_r = clamp(dot(_e2886, _e2887), 0f, 1f);
                    let _e2893 = nh_r;
                    let _e2894 = nh_r;
                    nh_r2_ = (_e2893 * _e2894);
                    let _e2899 = ndl;
                    let _e2903 = ndl;
                    road_sun_vis = (smoothstep(0f, 0.14f, _e2899) * mix(0.55f, 1f, _e2903));
                    if kMobileFast {
                        let _e2907 = nh_r2_;
                        let _e2908 = nh_r2_;
                        local_62 = (_e2907 * _e2908);
                    } else {
                        let _e2910 = nh_r;
                        let _e2911 = eff_gloss;
                        let _e2916 = safe_spec_pow(_e2910, max((_e2911 * 0.18f), 3.5f));
                        local_62 = _e2916;
                    }
                    let _e2918 = local_62;
                    broad_spec = _e2918;
                    let _e2920 = nh_r;
                    let _e2921 = eff_gloss;
                    let _e2922 = safe_spec_pow(_e2920, _e2921);
                    let _e2925 = broad_spec;
                    let _e2929 = road_spec_scale;
                    let _e2933 = road_layer_spec;
                    let _e2935 = fres_r;
                    let _e2937 = spec_mask;
                    let _e2939 = road_spec_mod;
                    let _e2941 = road_sun_vis;
                    let _e2943 = shade;
                    spec_r = (((((((((_e2922 * 0.68f) + (_e2925 * 0.26f)) * (_e2929 / 0.72f)) * _e2933) * _e2935) * _e2937) * _e2939) * _e2941) * _e2943);
                    let _e2946 = spec_r;
                    if kMobileFast {
                        local_63 = 1.15f;
                    } else {
                        local_63 = 2.2f;
                    }
                    let _e2950 = local_63;
                    spec_r = min(_e2946, _e2950);
                    let _e2952 = colour_4;
                    let _e2953 = sun_col;
                    let _e2954 = spec_r;
                    let _e2957 = draw;
                    colour_4 = (_e2952 + ((_e2953 * f32(_e2954)) * _e2957.up.w));
                }
            } else {
                let _e2964 = refl_strength;
                if ((kWorldPassMode != 2i) && (_e2964 > 0.01f)) {
                    {
                        let _e2968 = n_hp;
                        let _e2969 = h_v;
                        nh_g = clamp(dot(_e2968, _e2969), 0f, 1f);
                        let _e2977 = omv_s2_;
                        let _e2978 = omv_s;
                        fres_g = (0.14f + (0.48f * (_e2977 * _e2978)));
                        let _e2983 = nh_g;
                        let _e2985 = safe_spec_pow(_e2983, 6.5f);
                        let _e2988 = nh_g;
                        let _e2990 = safe_spec_pow(_e2988, 36f);
                        let _e2994 = fres_g;
                        let _e2996 = refl_mask;
                        let _e2998 = ndl;
                        let _e3000 = shade;
                        spec_g = ((((((_e2985 * 0.42f) + (_e2990 * 0.48f)) * _e2994) * _e2996) * _e2998) * _e3000);
                        let _e3003 = colour_4;
                        let _e3004 = sun_col;
                        let _e3005 = spec_g;
                        let _e3008 = draw;
                        colour_4 = (_e3003 + ((_e3004 * f32(_e3005)) * _e3008.up.w));
                    }
                } else {
                    let _e3013 = has_real_spec;
                    if _e3013 {
                        {
                            let _e3015 = t_1;
                            inv_bt = (1f / max(_e3015.z, 0.02f));
                            let _e3023 = t_1;
                            let _e3025 = inv_bt;
                            let _e3030 = t_1;
                            let _e3032 = inv_bt;
                            let _e3039 = t_1;
                            let _e3041 = t_1;
                            ochre_t = ((smoothstep(1.3f, 1.85f, (_e3023.x * _e3025)) * smoothstep(1.1f, 1.42f, (_e3030.y * _e3032))) * (1f - smoothstep(1.75f, 2.35f, (_e3039.x / max(_e3041.y, 0.02f)))));
                            let _e3052 = ochre_t;
                            matte_soil = mix(1f, 0.52f, _e3052);
                            let _e3057 = layer_b_w;
                            let _e3061 = layer_c_w;
                            let _e3064 = matte_soil;
                            terrain_layer_spec = ((mix(1f, 0.5f, _e3057) * mix(1f, 0.36f, _e3061)) * _e3064);
                            let _e3069 = layer_b_w;
                            let _e3072 = layer_c_w;
                            let _e3082 = ochre_t;
                            terrain_layer_gloss = (mix(14f, 8f, clamp(((_e3069 * 0.72f) + (_e3072 * 0.88f)), 0f, 1f)) * mix(1f, 0.45f, _e3082));
                            if kEnableSsr {
                                let _e3088 = spec_mask;
                                let _e3091 = terrain_layer_spec;
                                surf_gloss = clamp(((0.05f + (0.08f * _e3088)) * _e3091), 0f, 0.13f);
                            }
                            let _e3098 = omv_s2_;
                            let _e3099 = omv_s2_;
                            fres = (0.03f + (0.12f * (_e3098 * _e3099)));
                            let _e3104 = n_hp;
                            let _e3105 = h_v;
                            let _e3107 = terrain_layer_gloss;
                            let _e3108 = safe_spec_pow(dot(_e3104, _e3105), _e3107);
                            let _e3109 = fres;
                            let _e3111 = spec_mask;
                            let _e3113 = terrain_layer_spec;
                            let _e3115 = ndl;
                            let _e3117 = shade;
                            spec = ((((((_e3108 * _e3109) * _e3111) * _e3113) * _e3115) * _e3117) * 0.22f);
                            let _e3122 = colour_4;
                            let _e3123 = sun_col;
                            let _e3124 = spec;
                            let _e3127 = draw;
                            colour_4 = (_e3122 + ((_e3123 * f32(_e3124)) * _e3127.up.w));
                        }
                    }
                }
            }
        }
    }
    if kMobileFast {
        if (kWorldPassMode == 2i) {
            local_64 = 2i;
        } else {
            local_64 = 4i;
        }
        let _e3137 = local_64;
        local_65 = _e3137;
    } else {
        local_65 = 24i;
    }
    let _e3140 = local_65;
    hl_cap = _e3140;
    let _e3142 = headlights;
    let _e3148 = hl_cap;
    hl_count = min(i32((_e3142.count_night.x + 0.5f)), _e3148);
    let _e3151 = headlights;
    hl_night = _e3151.count_night.y;
    if (kWorldPassMode == 2i) {
        local_66 = 42f;
    } else {
        local_66 = 75f;
    }
    let _e3160 = local_66;
    hl_max_dist = _e3160;
    let _e3165 = hl_count;
    let _e3169 = hl_night;
    if kMobileFast {
        local_67 = 0.02f;
    } else {
        local_67 = 0.004f;
    }
    let _e3173 = local_67;
    let _e3177 = eye_dist;
    let _e3178 = hl_max_dist;
    let _e3180 = flags;
    if ((((!(kEnvProbe) && !(kWorldDayOnly)) && (_e3165 > 0i)) && (_e3169 > _e3173)) && (!(kMobileFast) || ((_e3177 < _e3178) && ((_e3180 & kFlagBillboard) == 0u)))) {
        {
            loop {
                let _e3192 = i_4;
                let _e3193 = hl_count;
                if !((_e3192 < _e3193)) {
                    break;
                }
                {
                    let _e3199 = i_4;
                    let _e3202 = headlights.beams[_e3199];
                    origin = _e3202.origin_range.xyz;
                    let _e3206 = i_4;
                    let _e3209 = headlights.beams[_e3206];
                    range = _e3209.origin_range.w;
                    let _e3213 = v_position_1;
                    let _e3214 = origin;
                    to_p = (_e3213 - _e3214);
                    let _e3217 = to_p;
                    let _e3218 = to_p;
                    d2_ = dot(_e3217, _e3218);
                    let _e3221 = d2_;
                    let _e3222 = range;
                    let _e3223 = range;
                    let _e3226 = d2_;
                    if ((_e3221 >= (_e3222 * _e3223)) || (_e3226 < 0.04f)) {
                        continue;
                    }
                    let _e3230 = i_4;
                    let _e3233 = headlights.beams[_e3230];
                    bdir = _e3233.dir_power.xyz;
                    let _e3237 = to_p;
                    let _e3238 = bdir;
                    fwd_dot = dot(_e3237, _e3238);
                    let _e3241 = fwd_dot;
                    if (_e3241 <= 0.15f) {
                        continue;
                    }
                    let _e3244 = i_4;
                    let _e3247 = headlights.beams[_e3244];
                    let _e3249 = v_position_1;
                    c_13 = (_e3247.proj * vec4<f32>(_e3249.x, _e3249.y, _e3249.z, 1f));
                    let _e3257 = c_13;
                    if (_e3257.w <= 0.05f) {
                        continue;
                    }
                    let _e3261 = c_13;
                    let _e3263 = c_13;
                    buv = (((_e3261.xy / vec2(_e3263.w)) * 0.5f) + vec2(0.5f));
                    let _e3273 = buv;
                    let _e3277 = buv;
                    let _e3282 = buv;
                    let _e3287 = buv;
                    if ((((_e3273.x <= 0f) || (_e3277.x >= 1f)) || (_e3282.y <= 0f)) || (_e3287.y >= 1f)) {
                        continue;
                    }
                    let _e3292 = buv;
                    let _e3293 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e3292);
                    ck = _e3293;
                    let _e3295 = ck;
                    let _e3297 = ck;
                    let _e3300 = ck;
                    let _e3303 = ck;
                    pattern = (max(max(_e3295.x, _e3297.y), _e3300.z) * max(_e3303.w, 0.25f));
                    let _e3309 = d2_;
                    dist = sqrt(_e3309);
                    let _e3313 = dist;
                    let _e3314 = range;
                    att = pow(clamp((1f - (_e3313 / _e3314)), 0f, 1f), 1.42f);
                    let _e3325 = buv;
                    let _e3331 = buv;
                    let _e3338 = buv;
                    let _e3345 = buv;
                    edge = (((smoothstep(0f, 0.16f, _e3325.x) * (1f - smoothstep(0.84f, 1f, _e3331.x))) * smoothstep(0f, 0.14f, _e3338.y)) * (1f - smoothstep(0.86f, 1f, _e3345.y)));
                    let _e3351 = n_14;
                    let _e3352 = to_p;
                    let _e3354 = dist;
                    nl_hl = dot(_e3351, vec3<f32>((-(_e3352) / vec3(_e3354))));
                    let _e3363 = nl_hl;
                    let _e3367 = nl_hl;
                    facing = (smoothstep(-0.05f, 0.04f, _e3363) * mix(0.32f, 1f, clamp(_e3367, 0f, 1f)));
                    let _e3374 = hl_sum;
                    let _e3375 = i_4;
                    let _e3378 = headlights.beams[_e3375];
                    let _e3386 = pattern;
                    let _e3388 = att;
                    let _e3390 = edge;
                    let _e3392 = facing;
                    let _e3394 = i_4;
                    let _e3397 = headlights.beams[_e3394];
                    hl_sum = (_e3374 + ((((((_e3378.color.xyz * vec3<f32>(1f, 0.98f, 0.94f)) * _e3386) * _e3388) * _e3390) * _e3392) * _e3397.dir_power.w));
                }
                continuing {
                    let _e3196 = i_4;
                    i_4 = (_e3196 + 1i);
                }
            }
            let _e3402 = hl_sum;
            let _e3405 = hl_sum;
            hl_sum = (_e3402 / (vec3(1f) + (_e3405 * 0.14f)));
            let _e3410 = is_road_pix;
            if _e3410 {
                let _e3411 = hl_sum;
                let _e3413 = road_layer_spec;
                let _e3415 = road_spec_mod;
                let _e3417 = spec_mask;
                local_68 = (_e3411 * (((0.12f * _e3413) * _e3415) * max(_e3417, 0.35f)));
            } else {
                local_68 = vec3(0f);
            }
            let _e3425 = local_68;
            hl_road_spec = _e3425;
            let _e3427 = colour_4;
            let _e3428 = albedo_shaded;
            let _e3429 = hl_sum;
            let _e3431 = hl_road_spec;
            let _e3433 = hl_night;
            let _e3435 = draw;
            colour_4 = (_e3427 + ((((_e3428 * _e3429) + _e3431) * _e3433) * _e3435.up.w));
        }
    }
    if kMobileFast {
        local_69 = 2i;
    } else {
        local_69 = 6i;
    }
    let _e3443 = local_69;
    dyn_cap = _e3443;
    let _e3445 = frame;
    let _e3452 = dyn_cap;
    dyn_count = clamp(i32((_e3445.dyn_light_meta.x + 0.5f)), 0i, _e3452);
    let _e3458 = dyn_count;
    let _e3462 = flags;
    if (((!(kEnvProbe) && !(kWorldDayOnly)) && (_e3458 > 0i)) && ((_e3462 & kFlagBillboard) == 0u)) {
        {
            let _e3473 = is_road_pix;
            if _e3473 {
                local_70 = 24f;
            } else {
                local_70 = 14f;
            }
            let _e3477 = local_70;
            w_spec_pow = _e3477;
            let _e3479 = is_road_pix;
            if _e3479 {
                let _e3481 = road_layer_spec;
                let _e3483 = road_spec_mod;
                let _e3485 = spec_mask;
                local_73 = (((0.28f * _e3481) * _e3483) * _e3485);
            } else {
                let _e3487 = refl_strength;
                if (_e3487 > 0.01f) {
                    let _e3491 = refl_mask;
                    local_72 = (0.35f * _e3491);
                } else {
                    let _e3493 = has_real_spec;
                    if _e3493 {
                        let _e3495 = spec_mask;
                        local_71 = (0.12f * _e3495);
                    } else {
                        local_71 = 0f;
                    }
                    let _e3499 = local_71;
                    local_72 = _e3499;
                }
                let _e3501 = local_72;
                local_73 = _e3501;
            }
            let _e3503 = local_73;
            w_spec_gain = _e3503;
            let _e3505 = frame;
            if (_e3505.ground_color.w >= -0.5f) {
                local_74 = 1f;
            } else {
                local_74 = 0f;
            }
            let _e3514 = local_74;
            let _e3517 = up_10;
            let _e3518 = sun_8;
            let _e3523 = frame;
            day_sun_w = ((_e3514 * smoothstep(0.06f, 0.3f, dot(_e3517, _e3518))) * (1f - clamp(_e3523.sky_color.w, 0f, 1f)));
            loop {
                let _e3534 = i_5;
                let _e3535 = dyn_count;
                if !((_e3534 < _e3535)) {
                    break;
                }
                {
                    let _e3541 = i_5;
                    let _e3544 = frame.dyn_light_pos[_e3541];
                    lpos = _e3544.xyz;
                    let _e3547 = i_5;
                    let _e3550 = frame.dyn_light_pos[_e3547];
                    radius = max(_e3550.w, 0.5f);
                    let _e3555 = lpos;
                    let _e3556 = v_position_1;
                    to_l = (_e3555 - _e3556);
                    let _e3559 = to_l;
                    let _e3560 = to_l;
                    d2_1 = dot(_e3559, _e3560);
                    let _e3563 = radius;
                    let _e3564 = radius;
                    r2_ = (_e3563 * _e3564);
                    let _e3567 = d2_1;
                    let _e3568 = r2_;
                    let _e3570 = d2_1;
                    if ((_e3567 >= _e3568) || (_e3570 < 0.0001f)) {
                        continue;
                    }
                    let _e3574 = d2_1;
                    dist_1 = sqrt(_e3574);
                    let _e3577 = to_l;
                    let _e3578 = dist_1;
                    L = vec3<f32>((_e3577 / vec3(_e3578)));
                    let _e3583 = n_14;
                    let _e3584 = L;
                    ndl_l = max(dot(_e3583, _e3584), 0f);
                    let _e3589 = ndl_l;
                    if (_e3589 <= 0.001f) {
                        continue;
                    }
                    let _e3592 = d2_1;
                    let _e3593 = r2_;
                    ratio = f32((_e3592 / _e3593));
                    let _e3598 = ratio;
                    let _e3599 = ratio;
                    win = clamp((1f - (_e3598 * _e3599)), 0f, 1f);
                    let _e3606 = win;
                    let _e3607 = win;
                    let _e3611 = d2_1;
                    att_1 = ((_e3606 * _e3607) / f32((1f + (0.28f * _e3611))));
                    let _e3617 = i_5;
                    let _e3620 = frame.dyn_light_col[_e3617];
                    raw_lc = _e3620.xyz;
                    let _e3623 = raw_lc;
                    let _e3625 = raw_lc;
                    let _e3630 = raw_lc;
                    let _e3632 = raw_lc;
                    is_red_brake = ((_e3623.x > (_e3625.y * 4.5f)) && (_e3630.x > (_e3632.z * 6f)));
                    let _e3639 = is_red_brake;
                    if _e3639 {
                        let _e3642 = day_sun_w;
                        local_75 = mix(1f, 0.05f, _e3642);
                    } else {
                        let _e3646 = day_sun_w;
                        local_75 = mix(1f, 0.65f, _e3646);
                    }
                    let _e3649 = local_75;
                    dyn_day_atten = _e3649;
                    let _e3651 = raw_lc;
                    let _e3652 = att_1;
                    let _e3653 = dyn_day_atten;
                    lcol = (_e3651 * (_e3652 * _e3653));
                    let _e3657 = dyn_diff;
                    let _e3658 = lcol;
                    let _e3659 = ndl_l;
                    dyn_diff = (_e3657 + (_e3658 * _e3659));
                    let _e3663 = w_spec_gain;
                    if (!(kMobileFast) && (_e3663 > 0.005f)) {
                        {
                            let _e3667 = L;
                            let _e3668 = view;
                            let _e3669 = safe_half_vec(_e3667, _e3668);
                            H_l = _e3669;
                            let _e3671 = n_14;
                            let _e3672 = H_l;
                            nh_l = clamp(dot(_e3671, _e3672), 0f, 1f);
                            let _e3678 = i_5;
                            let _e3681 = frame.dyn_light_col[_e3678];
                            spec_s = max(_e3681.w, 0f);
                            let _e3686 = dyn_spec;
                            let _e3687 = lcol;
                            let _e3688 = nh_l;
                            let _e3689 = w_spec_pow;
                            let _e3690 = safe_spec_pow(_e3688, _e3689);
                            let _e3693 = w_spec_gain;
                            let _e3694 = ndl_l;
                            let _e3696 = spec_s;
                            dyn_spec = (_e3686 + ((_e3687 * f32(_e3690)) * ((_e3693 * _e3694) * _e3696)));
                        }
                    }
                }
                continuing {
                    let _e3538 = i_5;
                    i_5 = (_e3538 + 1i);
                }
            }
            let _e3700 = colour_4;
            let _e3701 = albedo_shaded;
            let _e3702 = dyn_diff;
            let _e3704 = dyn_spec;
            let _e3706 = ao;
            let _e3708 = draw;
            colour_4 = (_e3700 + ((((_e3701 * _e3702) + _e3704) * _e3706) * _e3708.up.w));
        }
    }
    let _e3713 = has_em;
    if _e3713 {
        {
            let _e3714 = v_emissive_thresh_1;
            let _e3717 = v_emissive_thresh_1;
            let _e3720 = frame;
            lit_flag = smoothstep((_e3714 - 0.04f), (_e3717 + 0.04f), _e3720.sky_color.w);
            let _e3725 = lit_flag;
            let _e3726 = emissive_force;
            em_gain = max(_e3725, _e3726);
            let _e3729 = em_gain;
            if (_e3729 > 0.002f) {
                {
                    let _e3732 = v_uv0_1;
                    let _e3733 = draw;
                    em_uv = (_e3732 * _e3733.tint.xy);
                    let _e3738 = has_lm;
                    if _e3738 {
                        let _e3739 = em_uv;
                        let _e3740 = textureSample(layer_c_tex, layer_c_smp, _e3739);
                        local_76 = _e3740.xyz;
                    } else {
                        let _e3742 = em_uv;
                        let _e3743 = textureSample(light_map_tex, light_map_smp, _e3742);
                        local_76 = _e3743.xyz;
                    }
                    let _e3746 = local_76;
                    em = _e3746;
                    let _e3748 = colour_4;
                    let _e3749 = em;
                    let _e3750 = em_gain;
                    let _e3754 = draw;
                    colour_4 = (_e3748 + (((_e3749 * _e3750) * 1.6f) * _e3754.up.w));
                }
            }
        }
    }
    let _e3763 = frame;
    let _e3770 = has_lm;
    let _e3771 = has_em;
    if (((!(kWorldDayOnly) && (kWorldPassMode != 2i)) && (_e3763.ground_color.w < -0.5f)) && (_e3770 || _e3771)) {
        {
            let _e3774 = draw;
            ip = unpack2x16float(bitcast<u32>(_e3774.params.w));
            let _e3780 = frame;
            amb = _e3780.ambient_color.xyz;
            let _e3784 = has_lm;
            if _e3784 {
                {
                    let _e3785 = flags;
                    if ((_e3785 & kFlagAoMap) != 0u) {
                        let _e3789 = v_uv2_1;
                        let _e3790 = textureSample(ao_map_tex, ao_map_smp, _e3789);
                        local_77 = _e3790.y;
                    } else {
                        local_77 = 1f;
                    }
                    let _e3794 = local_77;
                    ao_i = _e3794;
                    let _e3796 = t_1;
                    let _e3798 = ip;
                    let _e3801 = v_uv2_1;
                    let _e3802 = sample_light_map_clamp(_e3801);
                    let _e3804 = ao_i;
                    let _e3807 = amb;
                    colour_4 = ((_e3796.xyz * _e3798.x) * (_e3802.xyz + ((_e3804 + 0.05f) * _e3807)));
                    let _e3811 = has_em;
                    if _e3811 {
                        let _e3812 = colour_4;
                        let _e3813 = v_uv0_1;
                        let _e3814 = draw;
                        let _e3818 = textureSample(layer_c_tex, layer_c_smp, (_e3813 * _e3814.tint.xy));
                        let _e3820 = ip;
                        colour_4 = (_e3812 + (_e3818.xyz * _e3820.x));
                    }
                }
            } else {
                {
                    let _e3824 = t_1;
                    let _e3826 = ip;
                    let _e3829 = amb;
                    let _e3831 = v_uv0_1;
                    let _e3832 = draw;
                    let _e3836 = textureSample(light_map_tex, light_map_smp, (_e3831 * _e3832.tint.xy));
                    let _e3838 = ip;
                    colour_4 = (((_e3824.xyz * _e3826.x) * _e3829) + (_e3836.xyz * _e3838.x));
                }
            }
            let _e3842 = colour_4;
            let _e3843 = draw;
            colour_4 = (_e3842 * _e3843.up.w);
        }
    }
    let _e3847 = colour_4;
    let _e3848 = eye_dist;
    let _e3849 = view;
    let _e3851 = up_10;
    let _e3852 = sun_8;
    let _e3853 = apply_haze_dir(_e3847, _e3848, -(_e3849), _e3851, _e3852);
    colour_4 = _e3853;
    let _e3856 = colour_4;
    let _e3857 = out_rgb(_e3856);
    encoded = _e3857;
    let _e3859 = blend_1;
    if (_e3859 == kAlpha) {
        {
            let _e3861 = encoded;
            let _e3862 = alpha;
            let _e3863 = (_e3861 * _e3862);
            let _e3864 = alpha;
            out_color = vec4<f32>(_e3863.x, _e3863.y, _e3863.z, _e3864);
            return;
        }
    } else {
        let _e3869 = blend_1;
        if ((_e3869 == kOpaque) && kLinearOut) {
            {
                let _e3872 = encoded;
                let _e3873 = surf_gloss;
                out_color = vec4<f32>(_e3872.x, _e3872.y, _e3872.z, _e3873);
                return;
            }
        } else {
            {
                let _e3878 = encoded;
                let _e3879 = alpha;
                out_color = vec4<f32>(_e3878.x, _e3878.y, _e3878.z, _e3879);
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
    let _e298 = out_color;
    return FragmentOutput(_e298);
}
