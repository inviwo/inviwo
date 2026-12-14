struct Parameters {
    viewport: vec2f,
    scale: f32,
    offset: f32,
    axis: u32,
    slice: u32,
    channel: u32,
    padding: u32,
}
@group(0) @binding(0) var<uniform> params: Parameters;
@group(0) @binding(1) var volume: texture_3d<f32>;

@fragment fn fragment(@builtin(position) pos: vec4f) -> @location(0) vec4f {
    let dims = textureDimensions(volume);
    let uv = pos.xy / params.viewport;
    var p = vec3u(0);
    p[params.axis] = params.slice;
    let u = (params.axis + 1u) % 3u;
    let v = (params.axis + 2u) % 3u;
    p[u] = u32(uv.x * f32(dims[u]));
    p[v] = u32(uv.y * f32(dims[v]));
    let c = textureLoad(volume, p, 0);
    let sampleValue = array(c.r, c.g, c.b, c.a, 0.0, 1.0)[params.channel];
    let intensity = clamp(sampleValue * params.scale + params.offset, 0.0, 1.0);
    return vec4f(vec3f(intensity), 1.0);
}
