struct Params {
    viewport: vec4i,
    region: vec4u,
    channels: vec4u,
    wrapping: vec2u,
    mode: u32,
    blend: u32,
    border: vec4f,
}
@group(0) @binding(0) var<uniform> params: Params;
@group(0) @binding(1) var image: texture_2d<f32>;
@group(0) @binding(2) var depths: texture_depth_2d;
@group(0) @binding(3) var ids: texture_2d<f32>;

struct Result {
    @location(0) color: vec4f,
    @location(1) picking: vec4f,
    @builtin(frag_depth) depth: f32,
}

fn wrap(i: i32, size: i32, mode: u32) -> i32 {
    if (mode == 0u) { return clamp(i, 0, size - 1); }
    let period = select(size, 2 * size, mode == 2u);
    let j = ((i % period) + period) % period;
    return select(j, period - 1 - j, j >= size);
}

fn load(p: vec2i) -> vec4f {
    let n = vec2i(params.region.zw);
    let q = vec2i(wrap(p.x, n.x, params.wrapping.x), wrap(p.y, n.y, params.wrapping.y));
    return textureLoad(image, q + vec2i(params.region.xy), 0);
}

// Filtering via textureLoad works with Float32 textures on the baseline device.
fn bilinear(p: vec2f) -> vec4f {
    let u = p * vec2f(params.region.zw) / vec2f(params.viewport.zw) - 0.5;
    let q = vec2i(floor(u));
    let f = fract(u);
    let a = mix(load(q), load(q + vec2i(1, 0)), f.x);
    let b = mix(load(q + vec2i(0, 1)), load(q + vec2i(1, 1)), f.x);
    return mix(a, b, f.y);
}

fn bicubic(p: vec2f) -> vec4f {
    // Match img_resample.frag's B-spline in output space. At fragment centers
    // the four weights on each axis are (1, 23, 23, 1) / 48, grouped in pairs.
    let a = floor(p) + vec2f(11.0 / 24.0);
    let b = floor(p) + vec2f(37.0 / 24.0);
    return 0.25 * (bilinear(a) + bilinear(vec2f(b.x, a.y)) +
                   bilinear(vec2f(a.x, b.y)) + bilinear(b));
}

@fragment fn fragment(@builtin(position) pos: vec4f) -> Result {
    let offset = vec2i(pos.xy) - params.viewport.xy;
    if (any(offset < vec2i(0)) || any(offset >= params.viewport.zw)) {
        return Result(params.border, vec4f(0), 1.0);
    }
    let p = vec2u(offset);
    let size = vec2u(params.viewport.zw);
    // Address IDs and depth at the same nearest texel. Never interpolate IDs.
    let n = params.region.zw;
    let q = params.region.xy + ((2u * p + vec2u(1)) * n) / (2u * size);
    let center = vec2f(p) + vec2f(0.5);
    var v: vec4f;
    if (params.mode == 2u) {
        v = bicubic(center);
    } else if (params.mode == 0u || all(n == size)) {
        v = textureLoad(image, q, 0);
    } else {
        v = bilinear(center);
    }
    let values = array(v.r, v.g, v.b, v.a, 0.0, 1.0);
    let ch = params.channels;
    let color = vec4f(values[ch.r], values[ch.g], values[ch.b], values[ch.a]);
    if (params.blend != 0u && color.a == 0.0) { discard; }
    return Result(color, textureLoad(ids, q, 0), textureLoad(depths, q, 0));
}
