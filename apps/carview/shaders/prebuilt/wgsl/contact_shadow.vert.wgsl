struct Frame {
    view_projection: mat4x4<f32>,
}

struct ShadowQuad {
    model: mat4x4<f32>,
    params: vec4<f32>,
    wheels_uv: vec4<f32>,
    edge_height: array<vec4<f32>, 2>,
}

struct VertexOutput {
    @location(0) v_uv: vec2<f32>,
    @location(1) @interpolate(flat) v_params: vec4<f32>,
    @location(2) @interpolate(flat) v_wheels: vec4<f32>,
    @builtin(position) gl_Position: vec4<f32>,
}

@group(0) @binding(0) 
var<uniform> frame: Frame;
@group(2) @binding(0) 
var<uniform> q: ShadowQuad;
var<private> v_uv: vec2<f32>;
var<private> v_params: vec4<f32>;
var<private> v_wheels: vec4<f32>;
var<private> gl_VertexIndex_1: u32;
var<private> gl_InstanceIndex_1: u32;
var<private> gl_Position: vec4<f32>;

fn main_1() {
    var corners: array<vec2<f32>, 6> = array<vec2<f32>, 6>(vec2<f32>(-1f, -1f), vec2<f32>(1f, -1f), vec2<f32>(1f, 1f), vec2<f32>(-1f, -1f), vec2<f32>(1f, 1f), vec2<f32>(-1f, 1f));
    var ring: array<vec2<f32>, 8> = array<vec2<f32>, 8>(vec2<f32>(-1f, -1f), vec2<f32>(0f, -1f), vec2<f32>(1f, -1f), vec2<f32>(1f, 0f), vec2<f32>(1f, 1f), vec2<f32>(0f, 1f), vec2<f32>(-1f, 1f), vec2<f32>(-1f, 0f));
    var c: vec2<f32>;
    var height: f32 = 0f;
    var vid: i32;
    var corner: i32;
    var i: i32;
    var local: vec2<f32>;
    var local_1: f32;
    var world: vec4<f32>;

    let _e93 = gl_VertexIndex_1;
    vid = i32(_e93);
    let _e97 = gl_InstanceIndex_1;
    if (i32(_e97) == 1i) {
        {
            let _e101 = vid;
            corner = (_e101 % 3i);
            let _e105 = vid;
            let _e108 = corner;
            i = ((((_e105 / 3i) + _e108) + 7i) % 8i);
            let _e115 = corner;
            if (_e115 == 0i) {
                local = vec2(0f);
            } else {
                let _e120 = i;
                let _e122 = ring[_e120];
                local = _e122;
            }
            let _e124 = local;
            c = _e124;
            let _e125 = corner;
            if (_e125 == 0i) {
                local_1 = 0f;
            } else {
                let _e129 = i;
                let _e132 = i;
                let _e138 = q.edge_height[(_e132 / 4i)][(_e129 % 4i)];
                local_1 = _e138;
            }
            let _e140 = local_1;
            height = _e140;
        }
    } else {
        {
            let _e141 = vid;
            let _e143 = corners[_e141];
            c = _e143;
        }
    }
    let _e144 = c;
    v_uv = _e144;
    let _e145 = q;
    v_params = _e145.params;
    let _e147 = q;
    v_wheels = _e147.wheels_uv;
    let _e149 = q;
    let _e151 = c;
    let _e153 = height;
    let _e154 = c;
    world = (_e149.model * vec4<f32>(_e151.x, _e153, _e154.y, 1f));
    let _e161 = frame;
    let _e163 = world;
    gl_Position = (_e161.view_projection * _e163);
    return;
}

@vertex 
fn main(@builtin(vertex_index) gl_VertexIndex: u32, @builtin(instance_index) gl_InstanceIndex: u32) -> VertexOutput {
    gl_VertexIndex_1 = gl_VertexIndex;
    gl_InstanceIndex_1 = gl_InstanceIndex;
    main_1();
    gl_Position.y = -(gl_Position.y);
    let _e23 = v_uv;
    let _e25 = v_params;
    let _e27 = v_wheels;
    let _e29 = gl_Position;
    return VertexOutput(_e23, _e25, _e27, _e29);
}
