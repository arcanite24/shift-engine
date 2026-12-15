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
}

struct ParticlePush {
    viewport_near: vec4<f32>,
    sun_dir: vec4<f32>,
    up_dir: vec4<f32>,
}

struct VertexOutput {
    @location(0) v_world_pos: vec3<f32>,
    @location(1) v_uv: vec2<f32>,
    @location(2) v_color: vec4<f32>,
    @location(3) v_light: vec4<f32>,
    @location(4) v_extra: vec4<f32>,
    @location(5) v_local_uv: vec2<f32>,
    @location(6) v_shadow_near: vec4<f32>,
    @builtin(position) gl_Position: vec4<f32>,
}

@group(0) @binding(0) 
var<uniform> frame: Frame;
@group(2) @binding(0) 
var<uniform> push_c: ParticlePush;
var<private> in_pos_sx_1: vec4<f32>;
var<private> in_vel_sy_1: vec4<f32>;
var<private> in_uv_rect_1: vec4<f32>;
var<private> in_color_1: vec4<f32>;
var<private> in_light_1: vec4<f32>;
var<private> in_extra_1: vec4<f32>;
var<private> v_world_pos: vec3<f32>;
var<private> v_uv: vec2<f32>;
var<private> v_color: vec4<f32>;
var<private> v_light: vec4<f32>;
var<private> v_extra: vec4<f32>;
var<private> v_local_uv: vec2<f32>;
var<private> v_shadow_near: vec4<f32>;
var<private> gl_VertexIndex_1: u32;
var<private> gl_Position: vec4<f32>;

fn main_1() {
    var corners: array<vec2<f32>, 6> = array<vec2<f32>, 6>(vec2<f32>(-0.5f, -0.5f), vec2<f32>(0.5f, -0.5f), vec2<f32>(0.5f, 0.5f), vec2<f32>(-0.5f, -0.5f), vec2<f32>(0.5f, 0.5f), vec2<f32>(-0.5f, 0.5f));
    var c: vec2<f32>;
    var pos: vec3<f32>;
    var to_eye: vec3<f32>;
    var dist: f32;
    var view_dir: vec3<f32>;
    var flags: u32;
    var vel_aligned: bool;
    var max_scr: f32;
    var max_world: f32;
    var sx: f32;
    var sy: f32;
    var right: vec3<f32>;
    var up: vec3<f32>;
    var vdir: vec3<f32>;
    var side: vec3<f32>;
    var sl: f32;
    var local: vec3<f32>;
    var ref_: vec3<f32>;
    var local_1: vec3<f32>;
    var ref_1: vec3<f32>;
    var base_r: vec3<f32>;
    var base_u: vec3<f32>;
    var cs: f32;
    var sn: f32;
    var world_p: vec3<f32>;
    var is_add: bool;
    var local_2: vec3<f32>;
    var tint_lin: vec3<f32>;
    var local_3: vec4<f32>;

    let _e102 = gl_VertexIndex_1;
    let _e107 = corners[(_e102 % 6u)];
    c = _e107;
    let _e109 = c;
    v_local_uv = (_e109 + vec2(0.5f));
    let _e113 = in_uv_rect_1;
    let _e115 = v_local_uv;
    let _e116 = in_uv_rect_1;
    v_uv = (_e113.xy + (_e115 * _e116.zw));
    let _e120 = in_pos_sx_1;
    pos = _e120.xyz;
    let _e123 = frame;
    let _e126 = pos;
    to_eye = (_e123.eye.xyz - _e126);
    let _e129 = to_eye;
    dist = length(_e129);
    let _e132 = dist;
    let _e135 = in_color_1;
    if ((_e132 < 0.08f) || (_e135.w <= 0.002f)) {
        {
            gl_Position = vec4<f32>(2f, 2f, 2f, 1f);
            v_color = vec4(0f);
            let _e148 = pos;
            v_world_pos = _e148;
            v_light = vec4(0f);
            v_extra = vec4(0f);
            v_local_uv = vec2(0f);
            v_shadow_near = vec4(2f);
            return;
        }
    }
    let _e157 = to_eye;
    let _e158 = dist;
    view_dir = (_e157 / vec3(_e158));
    let _e162 = in_extra_1;
    flags = u32((_e162.w + 0.5f));
    let _e168 = flags;
    vel_aligned = ((_e168 & 1u) != 0u);
    let _e174 = flags;
    max_scr = clamp((f32(((_e174 >> 8u) & 255u)) * 0.01f), 0.08f, 0.95f);
    let _e186 = dist;
    let _e187 = max_scr;
    max_world = max(((_e186 * _e187) * 1.35f), 0.22f);
    let _e194 = in_pos_sx_1;
    let _e198 = max_world;
    sx = min(max(_e194.w, 0.01f), _e198);
    let _e201 = in_vel_sy_1;
    let _e205 = max_world;
    sy = min(max(_e201.w, 0.01f), _e205);
    let _e210 = vel_aligned;
    let _e211 = in_vel_sy_1;
    let _e213 = in_vel_sy_1;
    if (_e210 && (dot(_e211.xyz, _e213.xyz) > 0.04f)) {
        {
            let _e219 = in_vel_sy_1;
            vdir = normalize(_e219.xyz);
            let _e223 = view_dir;
            let _e224 = vdir;
            side = cross(_e223, _e224);
            let _e227 = side;
            sl = length(_e227);
            let _e230 = sl;
            if (_e230 > 0.001f) {
                {
                    let _e233 = side;
                    let _e234 = sl;
                    right = (_e233 / vec3(_e234));
                    let _e237 = vdir;
                    up = _e237;
                }
            } else {
                {
                    let _e238 = view_dir;
                    if (abs(_e238.y) < 0.96f) {
                        local = vec3<f32>(0f, 1f, 0f);
                    } else {
                        local = vec3<f32>(1f, 0f, 0f);
                    }
                    let _e252 = local;
                    ref_ = _e252;
                    let _e254 = ref_;
                    let _e255 = view_dir;
                    right = normalize(cross(_e254, _e255));
                    let _e258 = view_dir;
                    let _e259 = right;
                    up = cross(_e258, _e259);
                }
            }
        }
    } else {
        {
            let _e261 = view_dir;
            if (abs(_e261.y) < 0.96f) {
                local_1 = vec3<f32>(0f, 1f, 0f);
            } else {
                local_1 = vec3<f32>(1f, 0f, 0f);
            }
            let _e275 = local_1;
            ref_1 = _e275;
            let _e277 = ref_1;
            let _e278 = view_dir;
            base_r = normalize(cross(_e277, _e278));
            let _e282 = view_dir;
            let _e283 = base_r;
            base_u = cross(_e282, _e283);
            let _e286 = in_extra_1;
            cs = cos(_e286.x);
            let _e290 = in_extra_1;
            sn = sin(_e290.x);
            let _e294 = base_r;
            let _e295 = cs;
            let _e297 = base_u;
            let _e298 = sn;
            right = ((_e294 * _e295) - (_e297 * _e298));
            let _e301 = base_r;
            let _e302 = sn;
            let _e304 = base_u;
            let _e305 = cs;
            up = ((_e301 * _e302) + (_e304 * _e305));
        }
    }
    let _e308 = pos;
    let _e309 = right;
    let _e310 = c;
    let _e312 = sx;
    let _e316 = up;
    let _e317 = c;
    let _e319 = sy;
    world_p = ((_e308 + (_e309 * (_e310.x * _e312))) + (_e316 * (_e317.y * _e319)));
    let _e324 = world_p;
    v_world_pos = _e324;
    let _e325 = flags;
    is_add = ((_e325 & 4u) != 0u);
    let _e331 = is_add;
    if _e331 {
        let _e332 = in_color_1;
        local_2 = _e332.xyz;
    } else {
        let _e334 = in_color_1;
        local_2 = pow(max(_e334.xyz, vec3(0f)), vec3(2.2f));
    }
    let _e343 = local_2;
    tint_lin = _e343;
    let _e345 = tint_lin;
    let _e346 = in_color_1;
    v_color = vec4<f32>(_e345.x, _e345.y, _e345.z, _e346.w);
    let _e352 = in_light_1;
    v_light = _e352;
    let _e353 = in_extra_1;
    let _e355 = in_extra_1;
    let _e357 = flags;
    let _e361 = dist;
    v_extra = vec4<f32>(_e353.y, _e355.z, f32((_e357 & 255u)), _e361);
    let _e363 = flags;
    let _e368 = is_add;
    let _e371 = frame;
    if ((((_e363 & 2u) != 0u) && !(_e368)) && (_e371.shadow.x >= 0.5f)) {
        let _e377 = frame;
        let _e379 = world_p;
        local_3 = (_e377.shadow_matrix * vec4<f32>(_e379.x, _e379.y, _e379.z, 1f));
    } else {
        local_3 = vec4(2f);
    }
    let _e389 = local_3;
    v_shadow_near = _e389;
    let _e390 = frame;
    let _e392 = world_p;
    gl_Position = (_e390.view_projection * vec4<f32>(_e392.x, _e392.y, _e392.z, 1f));
    return;
}

@vertex 
fn main(@location(0) in_pos_sx: vec4<f32>, @location(1) in_vel_sy: vec4<f32>, @location(2) in_uv_rect: vec4<f32>, @location(3) in_color: vec4<f32>, @location(4) in_light: vec4<f32>, @location(5) in_extra: vec4<f32>, @builtin(vertex_index) gl_VertexIndex: u32) -> VertexOutput {
    in_pos_sx_1 = in_pos_sx;
    in_vel_sy_1 = in_vel_sy;
    in_uv_rect_1 = in_uv_rect;
    in_color_1 = in_color;
    in_light_1 = in_light;
    in_extra_1 = in_extra;
    gl_VertexIndex_1 = gl_VertexIndex;
    main_1();
    gl_Position.y = -(gl_Position.y);
    let _e103 = v_world_pos;
    let _e105 = v_uv;
    let _e107 = v_color;
    let _e109 = v_light;
    let _e111 = v_extra;
    let _e113 = v_local_uv;
    let _e115 = v_shadow_near;
    let _e117 = gl_Position;
    return VertexOutput(_e103, _e105, _e107, _e109, _e111, _e113, _e115, _e117);
}
