struct StarPush {
    view_proj_rot: mat4x4<f32>,
    params: vec4<f32>,
    viewport_inv: vec4<f32>,
}

struct VertexOutput {
    @location(0) v_alpha: f32,
    @location(1) v_uv: vec2<f32>,
    @builtin(position) gl_Position: vec4<f32>,
}

@id(1) override kReverseZ: bool = false;

var<private> in_star_1: vec4<f32>;
@group(2) @binding(0) 
var<uniform> pc: StarPush;
var<private> v_alpha: f32;
var<private> v_uv: vec2<f32>;
var<private> gl_VertexIndex_1: u32;
var<private> gl_Position: vec4<f32>;

fn main_1() {
    var corners: array<vec2<f32>, 6> = array<vec2<f32>, 6>(vec2<f32>(-1f, -1f), vec2<f32>(1f, -1f), vec2<f32>(1f, 1f), vec2<f32>(-1f, -1f), vec2<f32>(1f, 1f), vec2<f32>(-1f, 1f));
    var corner: vec2<f32>;
    var kAxis: vec3<f32> = vec3<f32>(0.9848077f, 0f, 0.17364818f);
    var c: f32;
    var s: f32;
    var dir: vec3<f32>;
    var t: f32;
    var horizon: f32;
    var clip: vec4<f32>;
    var res_scale: f32;
    var size_px: f32;
    var ndc: vec2<f32>;
    var offset_ndc: vec2<f32>;
    var local: f32;

    let _e38 = gl_VertexIndex_1;
    let _e43 = corners[(_e38 % 6u)];
    corner = _e43;
    let _e45 = corner;
    v_uv = ((_e45 * 0.5f) + vec2(0.5f));
    let _e56 = pc;
    c = cos(_e56.viewport_inv.z);
    let _e61 = pc;
    s = sin(_e61.viewport_inv.z);
    let _e66 = in_star_1;
    let _e68 = c;
    let _e70 = kAxis;
    let _e71 = in_star_1;
    let _e74 = s;
    let _e77 = kAxis;
    let _e78 = kAxis;
    let _e79 = in_star_1;
    let _e84 = c;
    dir = (((_e66.xyz * _e68) + (cross(_e70, _e71.xyz) * _e74)) + ((_e77 * dot(_e78, _e79.xyz)) * (1f - _e84)));
    let _e89 = dir;
    let _e93 = pc;
    if ((_e89.y < 0f) || (_e93.params.w < 0.002f)) {
        {
            gl_Position = vec4<f32>(2f, 2f, 2f, 1f);
            v_alpha = 0f;
            return;
        }
    }
    let _e106 = in_star_1;
    let _e108 = pc;
    let _e112 = pc;
    let _e115 = pc;
    t = clamp(((_e106.w - _e108.params.x) / max((_e112.params.y - _e115.params.x), 0.0001f)), 0f, 1f);
    let _e128 = dir;
    horizon = smoothstep(0f, 0.12f, _e128.y);
    let _e132 = pc;
    let _e135 = t;
    let _e136 = pc;
    let _e143 = horizon;
    v_alpha = (((_e132.params.w * pow(_e135, (_e136.params.z + 2.5f))) * _e143) * 0.42f);
    let _e147 = v_alpha;
    if (_e147 <= 0.0005f) {
        {
            gl_Position = vec4<f32>(2f, 2f, 2f, 1f);
            v_alpha = 0f;
            return;
        }
    }
    let _e156 = pc;
    let _e158 = dir;
    clip = (_e156.view_proj_rot * vec4<f32>(_e158.x, _e158.y, _e158.z, 0f));
    let _e166 = clip;
    if (_e166.w <= 0.0001f) {
        {
            gl_Position = vec4<f32>(2f, 2f, 2f, 1f);
            v_alpha = 0f;
            return;
        }
    }
    let _e177 = pc;
    res_scale = clamp(((1f / max(_e177.viewport_inv.y, 0.00001f)) / 720f), 0.75f, 6f);
    let _e190 = pc;
    let _e195 = res_scale;
    size_px = max(1f, (max(_e190.viewport_inv.w, 1f) * _e195));
    let _e199 = clip;
    let _e201 = clip;
    ndc = (_e199.xy / vec2(_e201.w));
    let _e206 = corner;
    let _e207 = size_px;
    let _e208 = pc;
    offset_ndc = (_e206 * (_e207 * _e208.viewport_inv.xy));
    let _e214 = ndc;
    let _e215 = offset_ndc;
    let _e216 = (_e214 + _e215);
    if kReverseZ {
        local = 0f;
    } else {
        local = 1f;
    }
    let _e220 = local;
    gl_Position = vec4<f32>(_e216.x, _e216.y, _e220, 1f);
    return;
}

@vertex 
fn main(@location(0) in_star: vec4<f32>, @builtin(vertex_index) gl_VertexIndex: u32) -> VertexOutput {
    in_star_1 = in_star;
    gl_VertexIndex_1 = gl_VertexIndex;
    main_1();
    gl_Position.y = -(gl_Position.y);
    let _e20 = v_alpha;
    let _e22 = v_uv;
    let _e24 = gl_Position;
    return VertexOutput(_e20, _e22, _e24);
}
