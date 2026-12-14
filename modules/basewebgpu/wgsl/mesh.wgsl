struct Params {
    dataToClip: mat4x4f,
    fallback: vec4f,
    pickingId: u32,
    overrideColor: u32,
    padding: vec2u,
}
@group(0) @binding(0) var<uniform> params: Params;

struct Vertex {
    @builtin(position) clip: vec4f,
    @location(0) color: vec4f,
    @location(1) @interpolate(flat) id: u32,
}

// The generated vertex entry point supplies defaults for absent mesh attributes.
fn transform(position: vec4f, color: vec4f, id: u32) -> Vertex {
    let p = params.dataToClip * position;
    let clip = vec4f(p.x, -p.y, 0.5 * (p.z + p.w), p.w);
    return Vertex(clip, select(color, params.fallback, params.overrideColor != 0u), id);
}

// Interleave the high bits of RGB in the same order as PickingManager::indexToColor.
fn pickingColor(id: u32) -> vec4f {
    if (id == 0u) { return vec4f(0.0); }
    var rgb = vec3u(0);
    for (var i = 0u; i < 8u; i++) {
        let bits = vec3u(id >> (3u*i));
        let channels = (bits >> vec3u(2,1,0)) & vec3u(1);
        rgb |= channels << vec3u(7u-i);
    }
    return vec4f(vec3f(rgb) / 255.0, 1.0);
}

struct Result {
    @location(0) color: vec4f,
    @location(1) picking: vec4f,
}

@fragment fn fragment(v: Vertex) -> Result {
    return Result(v.color, pickingColor(v.id));
}
