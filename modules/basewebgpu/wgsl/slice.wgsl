struct Parameters {
    viewport: vec2f,
    scale: f32,
    offset: f32,
    axes: vec2u,
    reversed: vec2u,
    voxel: vec4u, // xyz position, channel
    center: vec2f,
    radius: f32,
    alphaOffset: f32,
    color: vec4f,
}
@group(0) @binding(0) var<uniform> params: Parameters;
@group(0) @binding(1) var volume: texture_3d<f32>;
@group(0) @binding(2) var lookup: texture_2d<f32>;

fn intensity(pos: vec2f) -> f32 {
    let dims = textureDimensions(volume);
    let size = vec2u(params.viewport);
    let pixel = vec2u(pos);
    let oriented = select(pixel, size - 1u - pixel, params.reversed != vec2u(0));
    let u = params.axes.x;
    let v = params.axes.y;
    let sampleIndex = (2u * oriented + 1u) * vec2u(dims[u], dims[v]) / (2u * size);
    var p = params.voxel.xyz;
    p[u] = sampleIndex.x;
    p[v] = sampleIndex.y;
    let c = textureLoad(volume, p, 0);
    let sampleValue = array(c.r, c.g, c.b, c.a, 0.0, 1.0)[params.voxel.w];
    return clamp(sampleValue * params.scale + params.offset, 0.0, 1.0);
}

fn mark(pos: vec2f, color: vec4f) -> vec4f {
    if (params.color.a == 0.0) { return color; }
    // The four arms meet a hollow square, leaving the selected sample visible.
    let d = abs(pos - params.center);
    let edge = max(d.x, d.y) - params.radius;
    let distance = select(-edge, min(edge, min(d.x, d.y)), edge >= 0.0);
    let coverage = max(0.0, 1.0 - distance);
    return mix(color, vec4f(params.color.rgb, 1.0), params.color.a * coverage);
}

@fragment fn fragment(@builtin(position) pos: vec4f) -> @location(0) vec4f {
    return mark(pos.xy, vec4f(vec3f(intensity(pos.xy)), 1.0));
}

@fragment fn mapped(@builtin(position) pos: vec4f) -> @location(0) vec4f {
    // Match BaseGL's linear, clamp-to-edge sampling without Float32 filtering.
    let width = i32(textureDimensions(lookup).x);
    let x = clamp(intensity(pos.xy) * f32(width) - 0.5, 0.0, f32(width - 1));
    let a = textureLoad(lookup, vec2i(i32(x), 0), 0);
    let b = textureLoad(lookup, vec2i(min(i32(x) + 1, width - 1), 0), 0);
    let color = mix(a, b, fract(x));
    return mark(pos.xy, vec4f(color.rgb, clamp(color.a + params.alphaOffset, 0.0, 1.0)));
}
