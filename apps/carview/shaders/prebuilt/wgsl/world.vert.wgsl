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
}

struct Draw {
    model: mat4x4<f32>,
    sun: vec4<f32>,
    up: vec4<f32>,
    tint: vec4<f32>,
    params: vec4<f32>,
}

struct VertexOutput {
    @location(0) v_position: vec3<f32>,
    @location(1) v_normal: vec3<f32>,
    @location(2) v_uv0_: vec2<f32>,
    @location(3) v_uv1_: vec2<f32>,
    @location(4) v_colour: vec4<f32>,
    @location(5) @interpolate(flat) v_fade: vec2<f32>,
    @location(7) v_uv2_: vec2<f32>,
    @location(8) @interpolate(flat) v_emissive_thresh: f32,
    @builtin(position) gl_Position: vec4<f32>,
}

const kFlagSky: u32 = 2u;
const kFlagBillboard: u32 = 32u;
const kFlagLodNear: u32 = 128u;
const kFlagLodFar: u32 = 256u;
const kFlagLodOne: u32 = 512u;
const kFlagWater: u32 = 32768u;
const kFlagVertexLit: u32 = 65536u;
const kFlagAnimFlag: u32 = 131072u;
const kFlagGrass: u32 = 262144u;
const kFarPush: f32 = 0.03f;

@id(1) override kReverseZ: bool = false;
@id(7) override kWorldVertMode: i32 = 0i;

var<private> in_position_1: vec3<f32>;
var<private> in_normal_1: vec4<f32>;
var<private> in_uv0_1: vec2<f32>;
var<private> in_uv1_1: vec2<f32>;
var<private> in_colour_1: vec4<f32>;
var<private> in_centre_1: vec4<i32>;
var<private> in_uv2_1: vec2<f32>;
@group(0) @binding(0) 
var<uniform> frame: Frame;
@group(2) @binding(0) 
var<uniform> draw: Draw;
var<private> v_position: vec3<f32>;
var<private> v_normal: vec3<f32>;
var<private> v_uv0_: vec2<f32>;
var<private> v_uv1_: vec2<f32>;
var<private> v_colour: vec4<f32>;
var<private> v_fade: vec2<f32>;
var<private> v_uv2_: vec2<f32>;
var<private> v_emissive_thresh: f32;
var<private> gl_Position: vec4<f32>;

fn dynamic_wind_xz(t_sec: f32, wind_spd: f32) -> vec2<f32> {
    var t_sec_1: f32;
    var wind_spd_1: f32;
    var ubo_dir: vec2<f32>;
    var ulen: f32;
    var local: vec2<f32>;
    var b: vec2<f32>;
    var da: f32;

    t_sec_1 = t_sec;
    wind_spd_1 = wind_spd;
    let _e105 = frame;
    let _e108 = frame;
    ubo_dir = vec2<f32>(_e105.env_basis_y.w, _e108.env_basis_z.w);
    let _e113 = ubo_dir;
    ulen = length(_e113);
    let _e116 = ulen;
    if (_e116 > 0.0001f) {
        let _e119 = ubo_dir;
        let _e120 = ulen;
        local = (_e119 / vec2(_e120));
    } else {
        local = vec2<f32>(0.8f, 0.6f);
    }
    let _e127 = local;
    b = _e127;
    let _e130 = t_sec_1;
    let _e133 = wind_spd_1;
    let _e140 = t_sec_1;
    da = ((0.14f * sin(((_e130 * 0.075f) * max(_e133, 0.4f)))) + (0.06f * cos((_e140 * 0.19f))));
    let _e147 = b;
    let _e149 = b;
    let _e151 = da;
    let _e154 = b;
    let _e156 = b;
    let _e158 = da;
    return normalize(vec2<f32>((_e147.x - (_e149.y * _e151)), (_e154.y + (_e156.x * _e158))));
}

fn resolve_wind_params(wspd: ptr<function, f32>, wamp: ptr<function, f32>) {
    (*wspd) = 1.45f;
    (*wamp) = 0.2f;
    return;
}

fn crysis_wind_waves(t_sec_2: f32, phase: f32) -> vec4<f32> {
    var t_sec_3: f32;
    var phase_1: f32;
    var kFreq: vec4<f32> = vec4<f32>(0.375f, 0.193f, 0.793f, 1.975f);
    var t: vec4<f32>;
    var s: vec4<f32>;

    t_sec_3 = t_sec_2;
    phase_1 = phase;
    let _e111 = t_sec_3;
    let _e112 = kFreq;
    let _e114 = phase_1;
    t = ((_e111 * _e112) + vec4(_e114));
    let _e119 = t;
    s = abs(((2f * fract(_e119)) - vec4(1f)));
    let _e127 = s;
    let _e128 = s;
    let _e132 = s;
    return ((_e127 * _e128) * (vec4(3f) - (2f * _e132)));
}

fn main_1() {
    var in_pos: vec3<f32>;
    var flags: u32;
    var sh_world: vec4<f32>;
    var sh_hidden: bool = false;
    var centre: vec3<f32>;
    var d: f32;
    var s_1: f32;
    var e: f32;
    var local_1: bool;
    var local_2: vec4<f32>;
    var local_3: vec2<f32>;
    var dir: vec3<f32>;
    var local_4: f32;
    var has_water_attr: bool;
    var kPiW: f32 = 3.1415927f;
    var phase_2: f32;
    var world: vec4<f32>;
    var normal_matrix: mat3x3<f32>;
    var centre_1: vec3<f32>;
    var d_1: f32;
    var s_2: f32;
    var e_1: f32;
    var local_5: bool;
    var hidden: bool;
    var u: vec3<f32>;
    var to_eye: vec3<f32>;
    var eye_dist: f32;
    var is_distant_proxy: bool;
    var local_6: f32;
    var near_start: f32;
    var local_7: f32;
    var near_end: f32;
    var s_3: f32;
    var far_end: f32;
    var far_start: f32;
    var e_2: f32;
    var r: vec3<f32>;
    var len: f32;
    var local_8: vec3<f32>;
    var bb_sway: vec3<f32> = vec3(0f);
    var t_bb: f32;
    var wspd_raw: f32;
    var wamp_raw: f32;
    var wspd_bb: f32;
    var wamp_bb: f32;
    var w_xz: vec2<f32>;
    var wind_world: vec3<f32>;
    var wlen: f32;
    var local_9: vec3<f32>;
    var wind_dir: vec3<f32>;
    var wind_side: vec3<f32>;
    var phase_3: f32;
    var gust: f32;
    var cross_gust: f32;
    var amp: f32;
    var local_10: vec3<f32>;
    var p0_bits: u32;
    var blend_v: u32;
    var is_decal_v: bool;
    var is_tree_sway: bool;
    var sway_to_eye: vec3<f32>;
    var rel_y: f32;
    var wspd_raw_1: f32;
    var wamp_raw_1: f32;
    var wamp_1: f32;
    var t_1: f32;
    var wspd_1: f32;
    var up_v: vec3<f32>;
    var sun_h: vec3<f32>;
    var sh_len: f32;
    var w_xz_1: vec2<f32>;
    var local_11: vec3<f32>;
    var wind_dir_1: vec3<f32>;
    var prop_base: vec3<f32>;
    var tree_phase: f32;
    var w_trunk: vec4<f32>;
    var w_leaf: vec4<f32>;
    var height_w: f32;
    var w_scale: f32;
    var bend_sig: f32;
    var bend_amp: f32;
    var rel_world: vec3<f32>;
    var orig_len: f32;
    var bent_rel: vec3<f32>;
    var pivot_world: vec3<f32>;
    var leaf_w: f32;
    var local_12: vec3<f32>;
    var n_dir: vec3<f32>;
    var flutter_n: f32;
    var flutter_y: f32;
    var flag_to_eye: vec3<f32>;
    var t_2: f32;
    var wspd_raw_2: f32;
    var wamp_raw_2: f32;
    var wspd_2: f32;
    var wamp_2: f32;
    var w_xz_2: vec2<f32>;
    var pin: f32;
    var phase_4: f32;
    var wave: f32;
    var horiz_n: vec3<f32>;
    var fallback_dir: vec3<f32>;
    var local_13: vec3<f32>;
    var wave_dir: vec3<f32>;
    var d_grass: f32;
    var local_14: f32;
    var grass_end: f32;
    var local_15: vec2<f32>;
    var placed: vec4<f32>;
    var ray: vec3<f32>;
    var dist: f32;
    var local_16: f32;
    var far_push: f32;
    var local_17: f32;
    var min_dist: f32;
    var scale: f32;
    var to_eye_1: vec3<f32>;
    var dist_1: f32;
    var view_dir: vec3<f32>;
    var local_18: vec3<f32>;
    var wn: vec3<f32>;
    var ndotv: f32;
    var pull: f32;
    var clip_b: vec4<f32>;

    let _e109 = in_position_1;
    in_pos = _e109;
    let _e111 = draw;
    flags = u32(round(_e111.params.y));
    if (kWorldVertMode != 0i) {
        {
            let _e119 = draw;
            let _e121 = in_pos;
            sh_world = (_e119.model * vec4<f32>(_e121.x, _e121.y, _e121.z, 1f));
            let _e131 = flags;
            let _e140 = flags;
            let _e145 = frame;
            if ((((_e131 & 896u) != 0u) && ((_e140 & kFlagBillboard) == 0u)) && (_e145.world_fade.y > 0f)) {
                {
                    let _e151 = sh_world;
                    let _e153 = draw;
                    let _e164 = in_centre_1;
                    centre = (_e151.xyz + (mat3x3<f32>(_e153.model[0].xyz, _e153.model[1].xyz, _e153.model[2].xyz) * (vec3<f32>(_e164.xyz) * 0.1f)));
                    let _e172 = centre;
                    let _e173 = frame;
                    d = length((_e172 - _e173.eye.xyz));
                    let _e179 = frame;
                    let _e182 = frame;
                    let _e185 = frame;
                    let _e189 = d;
                    s_1 = smoothstep(_e179.world_fade.x, (_e182.world_fade.x + _e185.world_fade.y), _e189);
                    let _e192 = frame;
                    let _e195 = frame;
                    let _e198 = d;
                    e = smoothstep(_e192.world_fade.z, _e195.world_fade.w, _e198);
                    let _e201 = flags;
                    if ((_e201 & kFlagLodNear) != 0u) {
                        let _e205 = s_1;
                        local_1 = (_e205 >= 1f);
                    } else {
                        let _e208 = e;
                        let _e211 = flags;
                        let _e215 = s_1;
                        local_1 = ((_e208 >= 1f) || (((_e211 & kFlagLodFar) != 0u) && (_e215 <= 0f)));
                    }
                    let _e221 = local_1;
                    sh_hidden = _e221;
                }
            }
            let _e223 = sh_hidden;
            if _e223 {
                local_2 = vec4<f32>(2f, 2f, 2f, 1f);
            } else {
                let _e229 = frame;
                let _e231 = sh_world;
                local_2 = (_e229.view_projection * _e231);
            }
            let _e234 = local_2;
            gl_Position = _e234;
            if (kWorldVertMode == 2i) {
                let _e237 = in_uv0_1;
                local_3 = _e237;
            } else {
                local_3 = vec2(0f);
            }
            let _e241 = local_3;
            v_uv0_ = _e241;
            v_position = vec3(0f);
            v_normal = vec3(0f);
            v_uv1_ = vec2(0f);
            v_uv2_ = vec2(0f);
            v_colour = vec4(1f);
            v_fade = vec2(0f);
            v_emissive_thresh = 0.06f;
            return;
        }
    } else {
        {
            v_fade = vec2(0f);
            let _e257 = flags;
            if ((_e257 & 8388608u) != 0u) {
                {
                    v_emissive_thresh = 0.25f;
                }
            } else {
                {
                    v_emissive_thresh = 0.06f;
                }
            }
            let _e264 = flags;
            if ((_e264 & kFlagSky) != 0u) {
                {
                    let _e268 = draw;
                    let _e279 = in_position_1;
                    dir = (mat3x3<f32>(_e268.model[0].xyz, _e268.model[1].xyz, _e268.model[2].xyz) * _e279);
                    let _e282 = dir;
                    v_position = _e282;
                    v_normal = vec3(0f);
                    v_uv0_ = vec2(0f);
                    v_uv1_ = vec2(0f);
                    v_uv2_ = vec2(0f);
                    v_colour = vec4(1f);
                    let _e293 = frame;
                    let _e295 = frame;
                    let _e298 = dir;
                    let _e299 = (_e295.eye.xyz + _e298);
                    gl_Position = (_e293.view_projection * vec4<f32>(_e299.x, _e299.y, _e299.z, 1f));
                    if kReverseZ {
                        local_4 = 0f;
                    } else {
                        let _e308 = gl_Position;
                        local_4 = (_e308.w * 0.9999999f);
                    }
                    let _e313 = local_4;
                    gl_Position.z = _e313;
                    return;
                }
            }
            let _e314 = flags;
            let _e318 = draw;
            let _e324 = in_colour_1;
            let _e329 = in_colour_1;
            let _e334 = frame;
            if ((((((_e314 & kFlagVertexLit) != 0u) && (_e318.params.w > 0.75f)) && (_e324.w > 0.01f)) && (_e329.w < 0.22f)) && (_e334.sky_color.w < 0.08f)) {
                {
                    gl_Position = vec4<f32>(2f, 2f, 2f, 1f);
                    v_position = vec3(0f);
                    v_normal = vec3(0f);
                    v_uv0_ = vec2(0f);
                    v_uv1_ = vec2(0f);
                    v_uv2_ = vec2(0f);
                    v_colour = vec4(0f);
                    return;
                }
            }
            let _e357 = flags;
            if ((_e357 & kFlagWater) != 0u) {
                {
                    let _e361 = in_colour_1;
                    let _e365 = in_colour_1;
                    let _e370 = in_colour_1;
                    let _e375 = in_colour_1;
                    let _e380 = in_uv0_1;
                    let _e381 = in_uv0_1;
                    has_water_attr = (((((_e361.x < 0.995f) || (_e365.y < 0.995f)) || (_e370.z < 0.995f)) || (_e375.w < 0.995f)) || (dot(_e380, _e381) > 0.000001f));
                    let _e387 = has_water_attr;
                    let _e388 = in_colour_1;
                    if (_e387 && (_e388.x > 0.001f)) {
                        {
                            let _e396 = in_colour_1;
                            let _e401 = frame;
                            let _e405 = kPiW;
                            let _e406 = ((((10f * _e396.w) - 5f) + _e401.env_basis_x.w) + _e405);
                            let _e408 = kPiW;
                            let _e409 = (2f * _e408);
                            let _e414 = kPiW;
                            phase_2 = ((_e406 - (floor((_e406 / _e409)) * _e409)) - _e414);
                            let _e418 = in_pos;
                            let _e421 = in_colour_1;
                            let _e424 = phase_2;
                            in_pos.y = (_e418.y + ((0.05f * _e421.x) * sin(_e424)));
                        }
                    }
                }
            }
            let _e428 = draw;
            let _e430 = in_pos;
            world = (_e428.model * vec4<f32>(_e430.x, _e430.y, _e430.z, 1f));
            let _e438 = draw;
            normal_matrix = mat3x3<f32>(_e438.model[0].xyz, _e438.model[1].xyz, _e438.model[2].xyz);
            let _e450 = flags;
            let _e459 = flags;
            let _e464 = frame;
            if ((((_e450 & 896u) != 0u) && ((_e459 & kFlagBillboard) == 0u)) && (_e464.world_fade.y > 0f)) {
                {
                    let _e470 = world;
                    let _e472 = normal_matrix;
                    let _e473 = in_centre_1;
                    centre_1 = (_e470.xyz + (_e472 * (vec3<f32>(_e473.xyz) * 0.1f)));
                    let _e481 = centre_1;
                    let _e482 = frame;
                    d_1 = length((_e481 - _e482.eye.xyz));
                    let _e488 = frame;
                    let _e491 = frame;
                    let _e494 = frame;
                    let _e498 = d_1;
                    s_2 = smoothstep(_e488.world_fade.x, (_e491.world_fade.x + _e494.world_fade.y), _e498);
                    let _e501 = frame;
                    let _e504 = frame;
                    let _e507 = d_1;
                    e_1 = smoothstep(_e501.world_fade.z, _e504.world_fade.w, _e507);
                    let _e510 = s_2;
                    let _e511 = e_1;
                    v_fade = vec2<f32>(_e510, _e511);
                    let _e513 = flags;
                    if ((_e513 & kFlagLodNear) != 0u) {
                        let _e517 = s_2;
                        local_5 = (_e517 >= 1f);
                    } else {
                        let _e520 = e_1;
                        let _e523 = flags;
                        let _e527 = s_2;
                        local_5 = ((_e520 >= 1f) || (((_e523 & kFlagLodFar) != 0u) && (_e527 <= 0f)));
                    }
                    let _e533 = local_5;
                    hidden = _e533;
                    let _e535 = hidden;
                    if _e535 {
                        {
                            gl_Position = vec4<f32>(2f, 2f, 2f, 1f);
                            v_position = vec3(0f);
                            v_normal = vec3(0f);
                            v_uv0_ = vec2(0f);
                            v_uv1_ = vec2(0f);
                            v_uv2_ = vec2(0f);
                            v_colour = vec4(0f);
                            return;
                        }
                    }
                }
            }
            let _e553 = flags;
            if ((_e553 & kFlagBillboard) != 0u) {
                {
                    let _e557 = normal_matrix;
                    let _e558 = in_normal_1;
                    u = normalize((_e557 * _e558.xyz));
                    let _e563 = frame;
                    let _e566 = world;
                    to_eye = (_e563.eye.xyz - _e566.xyz);
                    let _e570 = to_eye;
                    eye_dist = length(_e570);
                    v_fade = vec2<f32>(1f, 0f);
                    let _e576 = frame;
                    if (_e576.world_fade.y > 0f) {
                        {
                            let _e581 = flags;
                            is_distant_proxy = ((_e581 & kFlagLodFar) != 0u);
                            let _e586 = is_distant_proxy;
                            if _e586 {
                                let _e587 = frame;
                                local_6 = _e587.world_fade.z;
                            } else {
                                local_6 = 8f;
                            }
                            let _e592 = local_6;
                            near_start = _e592;
                            let _e594 = is_distant_proxy;
                            if _e594 {
                                let _e595 = frame;
                                let _e598 = frame;
                                local_7 = max(_e595.world_fade.w, (_e598.world_fade.z + 1f));
                            } else {
                                let _e604 = near_start;
                                let _e605 = frame;
                                local_7 = (_e604 + min(max(_e605.world_fade.y, 12f), 18f));
                            }
                            let _e614 = local_7;
                            near_end = _e614;
                            let _e616 = near_start;
                            let _e617 = near_end;
                            let _e618 = eye_dist;
                            s_3 = smoothstep(_e616, _e617, _e618);
                            let _e621 = frame;
                            far_end = clamp((_e621.world_fade.w * 3.1f), 820f, 2400f);
                            let _e630 = far_end;
                            let _e631 = frame;
                            far_start = (_e630 - max((_e631.world_fade.y * 8f), 180f));
                            let _e640 = far_start;
                            let _e641 = far_end;
                            let _e642 = eye_dist;
                            e_2 = smoothstep(_e640, _e641, _e642);
                            let _e645 = s_3;
                            let _e646 = e_2;
                            v_fade = vec2<f32>(_e645, _e646);
                            let _e648 = s_3;
                            let _e651 = e_2;
                            if ((_e648 <= 0.001f) || (_e651 >= 0.999f)) {
                                {
                                    gl_Position = vec4<f32>(2f, 2f, 2f, 1f);
                                    v_position = vec3(0f);
                                    v_normal = vec3(0f);
                                    v_uv0_ = vec2(0f);
                                    v_uv1_ = vec2(0f);
                                    v_uv2_ = vec2(0f);
                                    v_colour = vec4(0f);
                                    return;
                                }
                            }
                        }
                    }
                    let _e672 = u;
                    let _e673 = to_eye;
                    r = cross(_e672, _e673);
                    let _e676 = r;
                    len = length(_e676);
                    let _e679 = len;
                    if (_e679 > 0.0001f) {
                        let _e682 = r;
                        let _e683 = len;
                        local_8 = (_e682 / vec3(_e683));
                    } else {
                        local_8 = vec3<f32>(1f, 0f, 0f);
                    }
                    let _e691 = local_8;
                    r = _e691;
                    let _e695 = frame;
                    t_bb = _e695.env_basis_x.w;
                    resolve_wind_params((&wspd_raw), (&wamp_raw));
                    let _e705 = wspd_raw;
                    wspd_bb = max(_e705, 0.4f);
                    let _e709 = wamp_raw;
                    wamp_bb = clamp(_e709, 0f, 0.85f);
                    let _e714 = in_uv1_1;
                    let _e718 = wamp_bb;
                    let _e722 = eye_dist;
                    if (((_e714.y > 0.01f) && (_e718 > 0.001f)) && (_e722 < 260f)) {
                        {
                            let _e726 = t_bb;
                            let _e727 = wspd_bb;
                            let _e728 = dynamic_wind_xz(_e726, _e727);
                            w_xz = _e728;
                            let _e730 = frame;
                            let _e733 = w_xz;
                            let _e736 = frame;
                            let _e739 = w_xz;
                            wind_world = ((_e730.env_basis_x.xyz * _e733.x) + (_e736.env_basis_z.xyz * _e739.y));
                            let _e744 = wind_world;
                            let _e745 = u;
                            let _e746 = wind_world;
                            let _e747 = u;
                            wind_world = (_e744 - (_e745 * dot(_e746, _e747)));
                            let _e751 = wind_world;
                            wlen = length(_e751);
                            let _e754 = wlen;
                            if (_e754 > 0.0001f) {
                                let _e757 = wind_world;
                                let _e758 = wlen;
                                local_9 = (_e757 / vec3(_e758));
                            } else {
                                let _e761 = r;
                                local_9 = _e761;
                            }
                            let _e763 = local_9;
                            wind_dir = _e763;
                            let _e765 = u;
                            let _e766 = wind_dir;
                            wind_side = cross(_e765, _e766);
                            let _e769 = in_pos;
                            let _e771 = w_xz;
                            let _e775 = t_bb;
                            let _e776 = wspd_bb;
                            phase_3 = (dot(_e769.xz, (_e771 * 0.2f)) - ((_e775 * _e776) * 1.15f));
                            let _e782 = phase_3;
                            let _e785 = phase_3;
                            gust = (sin(_e782) + (0.35f * sin(((_e785 * 2.3f) + 1.1f))));
                            let _e794 = phase_3;
                            cross_gust = (sin(((_e794 * 1.47f) + 2.4f)) * 0.22f);
                            let _e803 = wamp_bb;
                            let _e804 = in_uv1_1;
                            amp = (_e803 * min((_e804.y * 0.045f), 0.4f));
                            let _e812 = wind_dir;
                            let _e813 = gust;
                            let _e815 = wind_side;
                            let _e816 = cross_gust;
                            let _e819 = amp;
                            bb_sway = (((_e812 * _e813) + (_e815 * _e816)) * _e819);
                        }
                    }
                    let _e821 = world;
                    let _e823 = world;
                    let _e825 = r;
                    let _e826 = in_uv1_1;
                    let _e829 = u;
                    let _e830 = in_uv1_1;
                    let _e834 = bb_sway;
                    let _e836 = (_e823.xyz + (((_e825 * _e826.x) + (_e829 * _e830.y)) + _e834));
                    world.x = _e836.x;
                    world.y = _e836.y;
                    world.z = _e836.z;
                    let _e843 = world;
                    v_position = _e843.xyz;
                    let _e845 = u;
                    let _e848 = to_eye;
                    v_normal = normalize(((_e845 * 0.65f) + (normalize((_e848 + vec3<f32>(0f, 0.001f, 0f))) * 0.35f)));
                    let _e859 = in_uv0_1;
                    v_uv0_ = _e859;
                    let _e860 = in_uv1_1;
                    v_uv1_ = _e860;
                    v_uv2_ = vec2(0f);
                    let _e863 = in_colour_1;
                    v_colour = _e863;
                    let _e864 = frame;
                    let _e866 = world;
                    gl_Position = (_e864.view_projection * _e866);
                    return;
                }
            }
            let _e868 = world;
            v_position = _e868.xyz;
            let _e870 = in_normal_1;
            let _e872 = in_normal_1;
            if (dot(_e870.xyz, _e872.xyz) > 0.01f) {
                let _e877 = normal_matrix;
                let _e878 = in_normal_1;
                local_10 = (_e877 * _e878.xyz);
            } else {
                local_10 = vec3(0f);
            }
            let _e884 = local_10;
            v_normal = _e884;
            let _e885 = draw;
            p0_bits = u32((_e885.params.x + 0.5f));
            let _e892 = p0_bits;
            blend_v = (_e892 & 3u);
            let _e896 = p0_bits;
            is_decal_v = ((_e896 & 4u) != 0u);
            let _e902 = flags;
            is_tree_sway = ((_e902 & 393216u) == 393216u);
            let _e912 = is_tree_sway;
            let _e913 = flags;
            if (_e912 && ((_e913 & kFlagWater) == 0u)) {
                {
                    let _e918 = world;
                    let _e920 = frame;
                    sway_to_eye = (_e918.xyz - _e920.eye.xyz);
                    let _e925 = in_centre_1;
                    rel_y = (-(f32(_e925.y)) * 0.1f);
                    resolve_wind_params((&wspd_raw_1), (&wamp_raw_1));
                    let _e938 = wamp_raw_1;
                    wamp_1 = clamp(_e938, 0f, 0.65f);
                    let _e943 = sway_to_eye;
                    let _e944 = sway_to_eye;
                    let _e950 = rel_y;
                    let _e954 = wamp_1;
                    if (((dot(_e943, _e944) < 9025f) && (_e950 > 1.2f)) && (_e954 > 0.001f)) {
                        {
                            let _e958 = frame;
                            t_1 = _e958.env_basis_x.w;
                            let _e962 = wspd_raw_1;
                            wspd_1 = max(_e962, 0.5f);
                            let _e966 = draw;
                            up_v = normalize(_e966.up.xyz);
                            let _e971 = draw;
                            let _e975 = up_v;
                            let _e976 = draw;
                            let _e980 = up_v;
                            sun_h = (-(_e971.sun.xyz) - (_e975 * dot(-(_e976.sun.xyz), _e980)));
                            let _e985 = sun_h;
                            sh_len = length(_e985);
                            let _e988 = t_1;
                            let _e989 = wspd_1;
                            let _e990 = dynamic_wind_xz(_e988, _e989);
                            w_xz_1 = _e990;
                            let _e992 = sh_len;
                            if (_e992 > 0.08f) {
                                let _e995 = sun_h;
                                let _e996 = sh_len;
                                local_11 = (_e995 / vec3(_e996));
                            } else {
                                let _e999 = frame;
                                let _e1002 = w_xz_1;
                                let _e1005 = frame;
                                let _e1008 = w_xz_1;
                                local_11 = normalize(((_e999.env_basis_x.xyz * _e1002.x) + (_e1005.env_basis_z.xyz * _e1008.y)));
                            }
                            let _e1014 = local_11;
                            wind_dir_1 = _e1014;
                            let _e1016 = in_pos;
                            let _e1017 = in_centre_1;
                            prop_base = (_e1016 + (vec3<f32>(_e1017.xyz) * 0.1f));
                            let _e1024 = prop_base;
                            let _e1026 = prop_base;
                            tree_phase = ((_e1024.x + _e1026.z) * 0.12f);
                            let _e1032 = t_1;
                            let _e1034 = wspd_1;
                            let _e1037 = tree_phase;
                            let _e1038 = crysis_wind_waves((_e1032 * (0.45f * _e1034)), _e1037);
                            w_trunk = _e1038;
                            let _e1040 = t_1;
                            let _e1042 = wspd_1;
                            let _e1045 = tree_phase;
                            let _e1046 = in_pos;
                            let _e1054 = crysis_wind_waves((_e1040 * (0.65f * _e1042)), (_e1045 + dot(_e1046.xyz, vec3<f32>(0.37f, 0.23f, 0.41f))));
                            w_leaf = _e1054;
                            let _e1058 = rel_y;
                            height_w = smoothstep(1.2f, 8.5f, _e1058);
                            let _e1061 = height_w;
                            let _e1062 = wamp_1;
                            w_scale = (_e1061 * min(_e1062, 0.55f));
                            let _e1067 = w_trunk;
                            let _e1070 = w_trunk;
                            bend_sig = ((((_e1067.x + (0.5f * _e1070.y)) / 1.5f) * 2f) - 1f);
                            let _e1081 = bend_sig;
                            let _e1082 = rel_y;
                            let _e1088 = w_scale;
                            bend_amp = ((_e1081 * min((_e1082 * 0.028f), 0.24f)) * _e1088);
                            let _e1091 = normal_matrix;
                            let _e1092 = in_centre_1;
                            rel_world = -((_e1091 * (vec3<f32>(_e1092.xyz) * 0.1f)));
                            let _e1100 = rel_world;
                            orig_len = length(_e1100);
                            let _e1103 = orig_len;
                            if (_e1103 > 0.05f) {
                                {
                                    let _e1106 = rel_world;
                                    let _e1107 = wind_dir_1;
                                    let _e1108 = bend_amp;
                                    bent_rel = (_e1106 + (_e1107 * _e1108));
                                    let _e1112 = world;
                                    let _e1114 = rel_world;
                                    pivot_world = (_e1112.xyz - _e1114);
                                    let _e1117 = world;
                                    let _e1119 = pivot_world;
                                    let _e1120 = bent_rel;
                                    let _e1122 = orig_len;
                                    let _e1124 = (_e1119 + (normalize(_e1120) * _e1122));
                                    world.x = _e1124.x;
                                    world.y = _e1124.y;
                                    world.z = _e1124.z;
                                }
                            } else {
                                {
                                    let _e1131 = world;
                                    let _e1133 = world;
                                    let _e1135 = wind_dir_1;
                                    let _e1136 = bend_amp;
                                    let _e1138 = (_e1133.xyz + (_e1135 * _e1136));
                                    world.x = _e1138.x;
                                    world.y = _e1138.y;
                                    world.z = _e1138.z;
                                }
                            }
                            let _e1145 = in_colour_1;
                            leaf_w = dot(_e1145.xyz, vec3(0.3333f));
                            let _e1151 = v_normal;
                            let _e1152 = v_normal;
                            if (dot(_e1151, _e1152) > 0.0001f) {
                                let _e1156 = v_normal;
                                local_12 = normalize(_e1156);
                            } else {
                                let _e1158 = wind_dir_1;
                                local_12 = _e1158;
                            }
                            let _e1160 = local_12;
                            n_dir = _e1160;
                            let _e1162 = w_leaf;
                            let _e1170 = w_scale;
                            flutter_n = ((((_e1162.z * 2f) - 1f) * 0.026f) * _e1170);
                            let _e1173 = w_leaf;
                            let _e1181 = w_scale;
                            flutter_y = ((((_e1173.w * 2f) - 1f) * 0.018f) * _e1181);
                            let _e1184 = world;
                            let _e1186 = world;
                            let _e1188 = n_dir;
                            let _e1189 = flutter_n;
                            let _e1191 = up_v;
                            let _e1192 = flutter_y;
                            let _e1195 = leaf_w;
                            let _e1197 = (_e1186.xyz + (((_e1188 * _e1189) + (_e1191 * _e1192)) * _e1195));
                            world.x = _e1197.x;
                            world.y = _e1197.y;
                            world.z = _e1197.z;
                            let _e1204 = world;
                            v_position = _e1204.xyz;
                        }
                    }
                }
            } else {
                let _e1206 = flags;
                if ((_e1206 & kFlagAnimFlag) != 0u) {
                    {
                        let _e1210 = world;
                        let _e1212 = frame;
                        flag_to_eye = (_e1210.xyz - _e1212.eye.xyz);
                        let _e1217 = flag_to_eye;
                        let _e1218 = flag_to_eye;
                        if (dot(_e1217, _e1218) < 12100f) {
                            {
                                let _e1224 = frame;
                                t_2 = _e1224.env_basis_x.w;
                                resolve_wind_params((&wspd_raw_2), (&wamp_raw_2));
                                let _e1234 = wspd_raw_2;
                                wspd_2 = clamp(max(_e1234, 0.8f), 0.8f, 2.2f);
                                let _e1241 = wamp_raw_2;
                                wamp_2 = clamp(_e1241, 0.05f, 0.45f);
                                let _e1246 = t_2;
                                let _e1247 = wspd_2;
                                let _e1248 = dynamic_wind_xz(_e1246, _e1247);
                                w_xz_2 = _e1248;
                                let _e1250 = in_uv0_1;
                                let _e1257 = in_colour_1;
                                let _e1259 = in_uv0_1;
                                pin = (clamp(_e1250.x, 0f, 1f) * smoothstep(0f, 0.25f, max(_e1257.w, _e1259.x)));
                                let _e1265 = in_pos;
                                let _e1267 = w_xz_2;
                                let _e1272 = w_xz_2;
                                phase_4 = dot(_e1265.xyz, vec3<f32>((_e1267.x * 1.35f), 0.65f, (_e1272.y * 1.35f)));
                                let _e1279 = t_2;
                                let _e1281 = wspd_2;
                                let _e1286 = phase_4;
                                let _e1290 = t_2;
                                let _e1293 = phase_4;
                                wave = (sin(((_e1279 * (2.6f + (_e1281 * 1.4f))) - _e1286)) + (0.25f * sin(((_e1290 * 5.4f) - (_e1293 * 1.6f)))));
                                let _e1301 = v_normal;
                                let _e1304 = v_normal;
                                horiz_n = vec3<f32>(_e1301.x, 0f, _e1304.z);
                                let _e1308 = frame;
                                let _e1311 = w_xz_2;
                                let _e1314 = frame;
                                let _e1317 = w_xz_2;
                                fallback_dir = normalize(((_e1308.env_basis_x.xyz * _e1311.x) + (_e1314.env_basis_z.xyz * _e1317.y)));
                                let _e1323 = horiz_n;
                                if (length(_e1323) > 0.15f) {
                                    let _e1327 = horiz_n;
                                    local_13 = normalize(_e1327);
                                } else {
                                    let _e1329 = fallback_dir;
                                    local_13 = _e1329;
                                }
                                let _e1331 = local_13;
                                wave_dir = _e1331;
                                let _e1333 = world;
                                let _e1335 = world;
                                let _e1337 = wave_dir;
                                let _e1338 = wave;
                                let _e1339 = pin;
                                let _e1342 = wamp_2;
                                let _e1348 = (_e1335.xyz + (_e1337 * ((_e1338 * _e1339) * (0.025f + (_e1342 * 0.07f)))));
                                world.x = _e1348.x;
                                world.y = _e1348.y;
                                world.z = _e1348.z;
                                let _e1355 = world;
                                v_position = _e1355.xyz;
                            }
                        }
                    }
                } else {
                    let _e1357 = flags;
                    if ((_e1357 & kFlagGrass) != 0u) {
                        {
                            let _e1361 = world;
                            let _e1363 = frame;
                            d_grass = length((_e1361.xyz - _e1363.eye.xyz));
                            let _e1369 = frame;
                            if (_e1369.world_fade.y > 0f) {
                                let _e1374 = frame;
                                local_14 = min(_e1374.world_fade.w, 150f);
                            } else {
                                local_14 = 150f;
                            }
                            let _e1381 = local_14;
                            grass_end = _e1381;
                            let _e1383 = d_grass;
                            let _e1384 = grass_end;
                            if (_e1383 >= _e1384) {
                                {
                                    gl_Position = vec4<f32>(2f, 2f, 2f, 1f);
                                    v_position = vec3(0f);
                                    v_normal = vec3(0f);
                                    v_uv0_ = vec2(0f);
                                    v_uv1_ = vec2(0f);
                                    v_uv2_ = vec2(0f);
                                    v_colour = vec4(0f);
                                    return;
                                }
                            }
                        }
                    }
                }
            }
            let _e1403 = in_uv0_1;
            v_uv0_ = _e1403;
            let _e1404 = flags;
            if ((_e1404 & kFlagWater) != 0u) {
                {
                    let _e1408 = in_uv1_1;
                    let _e1409 = in_uv1_1;
                    if (dot(_e1408, _e1409) > 0.000001f) {
                        let _e1413 = in_uv1_1;
                        local_15 = _e1413;
                    } else {
                        let _e1414 = in_pos;
                        local_15 = _e1414.xz;
                    }
                    let _e1417 = local_15;
                    v_uv1_ = _e1417;
                    let _e1418 = in_pos;
                    v_uv2_ = _e1418.xz;
                }
            } else {
                {
                    let _e1420 = in_uv1_1;
                    v_uv1_ = _e1420;
                    let _e1421 = in_uv2_1;
                    v_uv2_ = _e1421;
                }
            }
            let _e1422 = in_colour_1;
            v_colour = _e1422;
            let _e1423 = world;
            placed = _e1423;
            let _e1425 = draw;
            if (_e1425.params.z > 0.5f) {
                {
                    let _e1430 = world;
                    let _e1432 = frame;
                    ray = (_e1430.xyz - _e1432.eye.xyz);
                    let _e1437 = ray;
                    dist = length(_e1437);
                    let _e1440 = draw;
                    if (_e1440.params.z > 1.5f) {
                        local_16 = 0.08f;
                    } else {
                        let _e1450 = dist;
                        local_16 = mix(0.02f, 0.008f, smoothstep(250f, 500f, _e1450));
                    }
                    let _e1454 = local_16;
                    far_push = _e1454;
                    let _e1456 = draw;
                    if (_e1456.params.z > 1.5f) {
                        local_17 = 500f;
                    } else {
                        local_17 = 0f;
                    }
                    let _e1464 = local_17;
                    min_dist = _e1464;
                    let _e1467 = far_push;
                    let _e1469 = min_dist;
                    let _e1470 = dist;
                    scale = max((1f + _e1467), (_e1469 / max(_e1470, 0.5f)));
                    let _e1476 = placed;
                    let _e1478 = frame;
                    let _e1481 = ray;
                    let _e1482 = scale;
                    let _e1484 = (_e1478.eye.xyz + (_e1481 * _e1482));
                    placed.x = _e1484.x;
                    placed.y = _e1484.y;
                    placed.z = _e1484.z;
                }
            }
            let _e1491 = frame;
            let _e1493 = placed;
            gl_Position = (_e1491.view_projection * _e1493);
            let _e1495 = is_decal_v;
            let _e1496 = draw;
            if (_e1495 && (_e1496.params.z < 0.5f)) {
                {
                    let _e1502 = frame;
                    let _e1505 = placed;
                    to_eye_1 = (_e1502.eye.xyz - _e1505.xyz);
                    let _e1509 = to_eye_1;
                    dist_1 = length(_e1509);
                    let _e1512 = dist_1;
                    if (_e1512 > 0.35f) {
                        {
                            let _e1515 = to_eye_1;
                            let _e1516 = dist_1;
                            view_dir = (_e1515 / vec3(_e1516));
                            let _e1520 = v_normal;
                            if (length(_e1520) > 0.1f) {
                                let _e1524 = v_normal;
                                local_18 = normalize(_e1524);
                            } else {
                                local_18 = vec3<f32>(0f, 1f, 0f);
                            }
                            let _e1531 = local_18;
                            wn = _e1531;
                            let _e1533 = wn;
                            let _e1534 = view_dir;
                            ndotv = clamp(abs(dot(_e1533, _e1534)), 0.08f, 1f);
                            let _e1542 = ndotv;
                            let _e1545 = dist_1;
                            pull = min((0.06f / _e1542), min((0.35f * _e1545), 1.25f));
                            let _e1551 = frame;
                            let _e1553 = placed;
                            let _e1555 = view_dir;
                            let _e1556 = pull;
                            let _e1558 = (_e1553.xyz + (_e1555 * _e1556));
                            clip_b = (_e1551.view_projection * vec4<f32>(_e1558.x, _e1558.y, _e1558.z, 1f));
                            let _e1566 = clip_b;
                            if (_e1566.w > 0.00001f) {
                                {
                                    let _e1571 = clip_b;
                                    let _e1573 = clip_b;
                                    let _e1576 = gl_Position;
                                    gl_Position.z = ((_e1571.z / _e1573.w) * _e1576.w);
                                    return;
                                }
                            } else {
                                return;
                            }
                        }
                    } else {
                        return;
                    }
                }
            } else {
                return;
            }
        }
    }
}

@vertex 
fn main(@location(0) in_position: vec3<f32>, @location(1) in_normal: vec4<f32>, @location(2) in_uv0_: vec2<f32>, @location(3) in_uv1_: vec2<f32>, @location(4) in_colour: vec4<f32>, @location(5) in_centre: vec4<i32>, @location(6) in_uv2_: vec2<f32>) -> VertexOutput {
    in_position_1 = in_position;
    in_normal_1 = in_normal;
    in_uv0_1 = in_uv0_;
    in_uv1_1 = in_uv1_;
    in_colour_1 = in_colour;
    in_centre_1 = in_centre;
    in_uv2_1 = in_uv2_;
    main_1();
    gl_Position.y = -(gl_Position.y);
    let _e151 = v_position;
    let _e153 = v_normal;
    let _e155 = v_uv0_;
    let _e157 = v_uv1_;
    let _e159 = v_colour;
    let _e161 = v_fade;
    let _e163 = v_uv2_;
    let _e165 = v_emissive_thresh;
    let _e167 = gl_Position;
    return VertexOutput(_e151, _e153, _e155, _e157, _e159, _e161, _e163, _e165, _e167);
}
