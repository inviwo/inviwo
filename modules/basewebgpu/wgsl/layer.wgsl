struct Params {
    channels: vec4u,
    showDepth: u32,
}
@group(0) @binding(0) var<uniform> params: Params;
@group(0) @binding(1) var selected: texture_2d<f32>;
@group(0) @binding(2) var depths: texture_depth_2d;
@group(0) @binding(3) var ids: texture_2d<f32>;

struct Result {
    @location(0) color: vec4f,
    @location(1) picking: vec4f,
    @builtin(frag_depth) depth: f32,
}

@fragment fn fragment(@builtin(position) pos: vec4f) -> Result {
    let p = vec2i(pos.xy);
    let z = textureLoad(depths, p, 0);
    let id = textureLoad(ids, p, 0);
    if (params.showDepth != 0u) { return Result(vec4f(vec3f(z), 1.0), id, z); }
    let v = textureLoad(selected, p, 0);
    let values = array(v.r,v.g,v.b,v.a,0.0,1.0);
    let ch = params.channels;
    return Result(vec4f(values[ch.r],values[ch.g],values[ch.b],values[ch.a]), id, z);
}
