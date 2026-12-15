struct Parameters {
    viewport: vec2f,
    scale: f32,
    offset: f32,
    axes: vec2u,
    reversed: vec2u,
    voxel: vec4u, // xyz position, channel
    indicator: vec4f, // center in pixels, box radius, visible
    color: vec4f,
}
@group(0) @binding(0) var<uniform> params: Parameters;
@group(0) @binding(1) var volume: texture_3d<f32>;

@fragment fn fragment(@builtin(position) pos: vec4f) -> @location(0) vec4f {
    let dims = textureDimensions(volume);
    let size = vec2u(params.viewport);
    let pixel = vec2u(pos.xy);
    let oriented = select(pixel, size - 1u - pixel, params.reversed != vec2u(0));
    let u = params.axes.x;
    let v = params.axes.y;
    let sampleIndex = (2u * oriented + 1u) * vec2u(dims[u], dims[v]) / (2u * size);
    var p = params.voxel.xyz;
    p[u] = sampleIndex.x;
    p[v] = sampleIndex.y;
    let c = textureLoad(volume, p, 0);
    let sampleValue = array(c.r, c.g, c.b, c.a, 0.0, 1.0)[params.voxel.w];
    let intensity = clamp(sampleValue * params.scale + params.offset, 0.0, 1.0);
    var rgb = vec3f(intensity);
    if (params.indicator.w > 0.0) {
        // The four arms meet a hollow square, leaving the selected sample visible.
        let d = abs(pos.xy - params.indicator.xy);
        let edge = max(d.x, d.y) - params.indicator.z;
        let distance = select(-edge, min(edge, min(d.x, d.y)), edge >= 0.0);
        let coverage = max(0.0, 1.0 - distance);
        rgb = mix(rgb, params.color.rgb, params.color.a * coverage);
    }
    return vec4f(rgb, 1.0);
}
