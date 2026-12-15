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
    var blend_v: u32;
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
            blend_v = u32((_e885.params.x + 0.5f));
            let _e892 = flags;
            is_tree_sway = ((_e892 & 393216u) == 393216u);
            let _e902 = is_tree_sway;
            let _e903 = flags;
            if (_e902 && ((_e903 & kFlagWater) == 0u)) {
                {
                    let _e908 = world;
                    let _e910 = frame;
                    sway_to_eye = (_e908.xyz - _e910.eye.xyz);
                    let _e915 = in_centre_1;
                    rel_y = (-(f32(_e915.y)) * 0.1f);
                    resolve_wind_params((&wspd_raw_1), (&wamp_raw_1));
                    let _e928 = wamp_raw_1;
                    wamp_1 = clamp(_e928, 0f, 0.65f);
                    let _e933 = sway_to_eye;
                    let _e934 = sway_to_eye;
                    let _e940 = rel_y;
                    let _e944 = wamp_1;
                    if (((dot(_e933, _e934) < 9025f) && (_e940 > 1.2f)) && (_e944 > 0.001f)) {
                        {
                            let _e948 = frame;
                            t_1 = _e948.env_basis_x.w;
                            let _e952 = wspd_raw_1;
                            wspd_1 = max(_e952, 0.5f);
                            let _e956 = draw;
                            up_v = normalize(_e956.up.xyz);
                            let _e961 = draw;
                            let _e965 = up_v;
                            let _e966 = draw;
                            let _e970 = up_v;
                            sun_h = (-(_e961.sun.xyz) - (_e965 * dot(-(_e966.sun.xyz), _e970)));
                            let _e975 = sun_h;
                            sh_len = length(_e975);
                            let _e978 = t_1;
                            let _e979 = wspd_1;
                            let _e980 = dynamic_wind_xz(_e978, _e979);
                            w_xz_1 = _e980;
                            let _e982 = sh_len;
                            if (_e982 > 0.08f) {
                                let _e985 = sun_h;
                                let _e986 = sh_len;
                                local_11 = (_e985 / vec3(_e986));
                            } else {
                                let _e989 = frame;
                                let _e992 = w_xz_1;
                                let _e995 = frame;
                                let _e998 = w_xz_1;
                                local_11 = normalize(((_e989.env_basis_x.xyz * _e992.x) + (_e995.env_basis_z.xyz * _e998.y)));
                            }
                            let _e1004 = local_11;
                            wind_dir_1 = _e1004;
                            let _e1006 = in_pos;
                            let _e1007 = in_centre_1;
                            prop_base = (_e1006 + (vec3<f32>(_e1007.xyz) * 0.1f));
                            let _e1014 = prop_base;
                            let _e1016 = prop_base;
                            tree_phase = ((_e1014.x + _e1016.z) * 0.12f);
                            let _e1022 = t_1;
                            let _e1024 = wspd_1;
                            let _e1027 = tree_phase;
                            let _e1028 = crysis_wind_waves((_e1022 * (0.45f * _e1024)), _e1027);
                            w_trunk = _e1028;
                            let _e1030 = t_1;
                            let _e1032 = wspd_1;
                            let _e1035 = tree_phase;
                            let _e1036 = in_pos;
                            let _e1044 = crysis_wind_waves((_e1030 * (0.65f * _e1032)), (_e1035 + dot(_e1036.xyz, vec3<f32>(0.37f, 0.23f, 0.41f))));
                            w_leaf = _e1044;
                            let _e1048 = rel_y;
                            height_w = smoothstep(1.2f, 8.5f, _e1048);
                            let _e1051 = height_w;
                            let _e1052 = wamp_1;
                            w_scale = (_e1051 * min(_e1052, 0.55f));
                            let _e1057 = w_trunk;
                            let _e1060 = w_trunk;
                            bend_sig = ((((_e1057.x + (0.5f * _e1060.y)) / 1.5f) * 2f) - 1f);
                            let _e1071 = bend_sig;
                            let _e1072 = rel_y;
                            let _e1078 = w_scale;
                            bend_amp = ((_e1071 * min((_e1072 * 0.028f), 0.24f)) * _e1078);
                            let _e1081 = normal_matrix;
                            let _e1082 = in_centre_1;
                            rel_world = -((_e1081 * (vec3<f32>(_e1082.xyz) * 0.1f)));
                            let _e1090 = rel_world;
                            orig_len = length(_e1090);
                            let _e1093 = orig_len;
                            if (_e1093 > 0.05f) {
                                {
                                    let _e1096 = rel_world;
                                    let _e1097 = wind_dir_1;
                                    let _e1098 = bend_amp;
                                    bent_rel = (_e1096 + (_e1097 * _e1098));
                                    let _e1102 = world;
                                    let _e1104 = rel_world;
                                    pivot_world = (_e1102.xyz - _e1104);
                                    let _e1107 = world;
                                    let _e1109 = pivot_world;
                                    let _e1110 = bent_rel;
                                    let _e1112 = orig_len;
                                    let _e1114 = (_e1109 + (normalize(_e1110) * _e1112));
                                    world.x = _e1114.x;
                                    world.y = _e1114.y;
                                    world.z = _e1114.z;
                                }
                            } else {
                                {
                                    let _e1121 = world;
                                    let _e1123 = world;
                                    let _e1125 = wind_dir_1;
                                    let _e1126 = bend_amp;
                                    let _e1128 = (_e1123.xyz + (_e1125 * _e1126));
                                    world.x = _e1128.x;
                                    world.y = _e1128.y;
                                    world.z = _e1128.z;
                                }
                            }
                            let _e1135 = in_colour_1;
                            leaf_w = dot(_e1135.xyz, vec3(0.3333f));
                            let _e1141 = v_normal;
                            let _e1142 = v_normal;
                            if (dot(_e1141, _e1142) > 0.0001f) {
                                let _e1146 = v_normal;
                                local_12 = normalize(_e1146);
                            } else {
                                let _e1148 = wind_dir_1;
                                local_12 = _e1148;
                            }
                            let _e1150 = local_12;
                            n_dir = _e1150;
                            let _e1152 = w_leaf;
                            let _e1160 = w_scale;
                            flutter_n = ((((_e1152.z * 2f) - 1f) * 0.026f) * _e1160);
                            let _e1163 = w_leaf;
                            let _e1171 = w_scale;
                            flutter_y = ((((_e1163.w * 2f) - 1f) * 0.018f) * _e1171);
                            let _e1174 = world;
                            let _e1176 = world;
                            let _e1178 = n_dir;
                            let _e1179 = flutter_n;
                            let _e1181 = up_v;
                            let _e1182 = flutter_y;
                            let _e1185 = leaf_w;
                            let _e1187 = (_e1176.xyz + (((_e1178 * _e1179) + (_e1181 * _e1182)) * _e1185));
                            world.x = _e1187.x;
                            world.y = _e1187.y;
                            world.z = _e1187.z;
                            let _e1194 = world;
                            v_position = _e1194.xyz;
                        }
                    }
                }
            } else {
                let _e1196 = flags;
                if ((_e1196 & kFlagAnimFlag) != 0u) {
                    {
                        let _e1200 = frame;
                        t_2 = _e1200.env_basis_x.w;
                        resolve_wind_params((&wspd_raw_2), (&wamp_raw_2));
                        let _e1210 = wspd_raw_2;
                        wspd_2 = clamp(max(_e1210, 0.8f), 0.8f, 2.2f);
                        let _e1217 = wamp_raw_2;
                        wamp_2 = clamp(_e1217, 0.05f, 0.45f);
                        let _e1222 = t_2;
                        let _e1223 = wspd_2;
                        let _e1224 = dynamic_wind_xz(_e1222, _e1223);
                        w_xz_2 = _e1224;
                        let _e1226 = in_uv0_1;
                        let _e1233 = in_colour_1;
                        let _e1235 = in_uv0_1;
                        pin = (clamp(_e1226.x, 0f, 1f) * smoothstep(0f, 0.25f, max(_e1233.w, _e1235.x)));
                        let _e1241 = in_pos;
                        let _e1243 = w_xz_2;
                        let _e1248 = w_xz_2;
                        phase_4 = dot(_e1241.xyz, vec3<f32>((_e1243.x * 1.35f), 0.65f, (_e1248.y * 1.35f)));
                        let _e1255 = t_2;
                        let _e1257 = wspd_2;
                        let _e1262 = phase_4;
                        let _e1266 = t_2;
                        let _e1269 = phase_4;
                        wave = (sin(((_e1255 * (2.6f + (_e1257 * 1.4f))) - _e1262)) + (0.25f * sin(((_e1266 * 5.4f) - (_e1269 * 1.6f)))));
                        let _e1277 = v_normal;
                        let _e1280 = v_normal;
                        horiz_n = vec3<f32>(_e1277.x, 0f, _e1280.z);
                        let _e1284 = frame;
                        let _e1287 = w_xz_2;
                        let _e1290 = frame;
                        let _e1293 = w_xz_2;
                        fallback_dir = normalize(((_e1284.env_basis_x.xyz * _e1287.x) + (_e1290.env_basis_z.xyz * _e1293.y)));
                        let _e1299 = horiz_n;
                        if (length(_e1299) > 0.15f) {
                            let _e1303 = horiz_n;
                            local_13 = normalize(_e1303);
                        } else {
                            let _e1305 = fallback_dir;
                            local_13 = _e1305;
                        }
                        let _e1307 = local_13;
                        wave_dir = _e1307;
                        let _e1309 = world;
                        let _e1311 = world;
                        let _e1313 = wave_dir;
                        let _e1314 = wave;
                        let _e1315 = pin;
                        let _e1318 = wamp_2;
                        let _e1324 = (_e1311.xyz + (_e1313 * ((_e1314 * _e1315) * (0.025f + (_e1318 * 0.07f)))));
                        world.x = _e1324.x;
                        world.y = _e1324.y;
                        world.z = _e1324.z;
                        let _e1331 = world;
                        v_position = _e1331.xyz;
                    }
                } else {
                    let _e1333 = flags;
                    if ((_e1333 & kFlagGrass) != 0u) {
                        {
                            let _e1337 = world;
                            let _e1339 = frame;
                            d_grass = length((_e1337.xyz - _e1339.eye.xyz));
                            let _e1345 = frame;
                            if (_e1345.world_fade.y > 0f) {
                                let _e1350 = frame;
                                local_14 = min(_e1350.world_fade.w, 150f);
                            } else {
                                local_14 = 150f;
                            }
                            let _e1357 = local_14;
                            grass_end = _e1357;
                            let _e1359 = d_grass;
                            let _e1360 = grass_end;
                            if (_e1359 >= _e1360) {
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
            let _e1379 = in_uv0_1;
            v_uv0_ = _e1379;
            let _e1380 = flags;
            if ((_e1380 & kFlagWater) != 0u) {
                {
                    let _e1384 = in_uv1_1;
                    let _e1385 = in_uv1_1;
                    if (dot(_e1384, _e1385) > 0.000001f) {
                        let _e1389 = in_uv1_1;
                        local_15 = _e1389;
                    } else {
                        let _e1390 = in_pos;
                        local_15 = _e1390.xz;
                    }
                    let _e1393 = local_15;
                    v_uv1_ = _e1393;
                    let _e1394 = in_pos;
                    v_uv2_ = _e1394.xz;
                }
            } else {
                {
                    let _e1396 = in_uv1_1;
                    v_uv1_ = _e1396;
                    let _e1397 = in_uv2_1;
                    v_uv2_ = _e1397;
                }
            }
            let _e1398 = in_colour_1;
            v_colour = _e1398;
            let _e1399 = world;
            placed = _e1399;
            let _e1401 = draw;
            if (_e1401.params.z > 0.5f) {
                {
                    let _e1406 = world;
                    let _e1408 = frame;
                    ray = (_e1406.xyz - _e1408.eye.xyz);
                    let _e1413 = ray;
                    dist = length(_e1413);
                    let _e1416 = draw;
                    if (_e1416.params.z > 1.5f) {
                        local_16 = 0.08f;
                    } else {
                        let _e1426 = dist;
                        local_16 = mix(0.02f, 0.008f, smoothstep(250f, 500f, _e1426));
                    }
                    let _e1430 = local_16;
                    far_push = _e1430;
                    let _e1432 = draw;
                    if (_e1432.params.z > 1.5f) {
                        local_17 = 500f;
                    } else {
                        local_17 = 0f;
                    }
                    let _e1440 = local_17;
                    min_dist = _e1440;
                    let _e1443 = far_push;
                    let _e1445 = min_dist;
                    let _e1446 = dist;
                    scale = max((1f + _e1443), (_e1445 / max(_e1446, 0.5f)));
                    let _e1452 = placed;
                    let _e1454 = frame;
                    let _e1457 = ray;
                    let _e1458 = scale;
                    let _e1460 = (_e1454.eye.xyz + (_e1457 * _e1458));
                    placed.x = _e1460.x;
                    placed.y = _e1460.y;
                    placed.z = _e1460.z;
                }
            }
            let _e1467 = frame;
            let _e1469 = placed;
            gl_Position = (_e1467.view_projection * _e1469);
            return;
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
