struct Params {
    channels: vec4u,
    wrapping: vec2u,
    linear: u32,
    operation: u32,
    metric: mat2x2f,
    channel: u32,
    width: u32,
    scale: f32,
    alpha: f32,
}
@group(0) @binding(0) var<uniform> params: Params;
@group(0) @binding(1) var image: texture_2d<f32>;

// These filters also work on unfilterable Float32 textures. Apply the layer's
// addressing modes explicitly, including kernels wider than the input.
fn wrap(i: i32, size: i32, mode: u32) -> i32 {
    if (mode == 0u) { return clamp(i, 0, size - 1); }
    let period = select(size, 2 * size, mode == 2u);
    let j = ((i % period) + period) % period;
    return select(j, period - 1 - j, j >= size);
}

fn load(p: vec2i) -> vec4f {
    let n = vec2i(textureDimensions(image));
    let q = vec2i(wrap(p.x, n.x, params.wrapping.x), wrap(p.y, n.y, params.wrapping.y));
    return textureLoad(image, q, 0);
}

fn sampleColor(p: vec2i) -> vec4f {
    let v = load(p);
    let values = array(v.r, v.g, v.b, v.a, 0.0, 1.0);
    let ch = params.channels;
    return vec4f(values[ch.r], values[ch.g], values[ch.b], values[ch.a]);
}

const dx = vec2i(1, 0);
const dy = vec2i(0, 1);

fn derivative(p: vec2i) -> vec4f {
    let du = 0.5 * (sampleColor(p + dx) - sampleColor(p - dx));
    let dv = 0.5 * (sampleColor(p + dy) - sampleColor(p - dy));
    let n = vec2f(textureDimensions(image));
    if (params.operation == 0u) {
        let d = vec2f(du[params.channel], dv[params.channel]) * n * params.scale;
        return vec4f(params.metric * d, 0.0, 1.0);
    }
    // BaseGL stores the two columns in RG and BA, scaling each component
    // by the corresponding image dimension when renormalization is enabled.
    let factor = select(vec2f(1.0), n, params.scale != 0.0);
    return vec4f(du.xy * factor, dv.xy * factor);
}

fn intensity(p: vec2i) -> f32 {
    return dot(sampleColor(p).rgb, vec3f(1.0 / 3.0));
}

fn edges(p: vec2i) -> vec4f {
    let ll = intensity(p - dx - dy);
    let lr = intensity(p + dx - dy);
    let ul = intensity(p - dx + dy);
    let ur = intensity(p + dx + dy);
    // Keep the asymmetric diagonal terms of BaseGL's img_findedges.frag.
    let x = 2.0 * (intensity(p + dx) - intensity(p - dx)) + ul - lr;
    let y = 2.0 * (intensity(p + dy) - intensity(p - dy)) + lr + ur - ll - ul;
    let strength = length(vec2f(x, y));
    return vec4f(mix(sampleColor(p).rgb, vec3f(strength), params.alpha), 1.0);
}

fn highPass(p: vec2i) -> vec4f {
    let center = load(p);
    let radius = i32(params.width) / 2;
    if (radius == 0) { return center; }
    var sum = vec3f(0.0);
    for (var y = -radius; y < radius; y++) {
        for (var x = -radius; x < radius; x++) {
            // The GL kernel samples texel corners, offset by half a pixel.
            let q = p + vec2i(x, y);
            var v = load(q).rgb;
            if (params.linear != 0u) {
                v = 0.25 * (v + load(q - dx).rgb + load(q - dy).rgb + load(q - dx - dy).rgb);
            }
            sum += v;
        }
    }
    let diff = center.rgb - sum / f32(4 * radius * radius);
    let rgb = select((diff + vec3f(1.0)) * 0.5, center.rgb + diff, params.scale != 0.0);
    return vec4f(rgb, center.a);
}

fn lowPass(p: vec2i) -> vec4f {
    let axis = select(dy, dx, params.operation == 4u);
    let size = i32(params.width);
    let center = 0.5 * f32(size - 1);
    var sum = vec3f(0.0);
    var total = 0.0;
    for (var i = 0; i < size; i++) {
        let delta = f32(i) - center;
        let q = p + axis * (i - (size - 1) / 2);
        var v = load(q).rgb;
        if (params.linear != 0u && size % 2 == 0) {
            v = 0.5 * (v + load(q - axis).rgb);
        }
        let weight = exp(delta * delta * params.scale);
        sum += weight * v;
        total += weight;
    }
    return vec4f(sum / total, load(p).a);
}

@fragment fn fragment(@builtin(position) pos: vec4f) -> @location(0) vec4f {
    let p = vec2i(pos.xy);
    switch params.operation {
        case 0u, 1u: { return derivative(p); }
        case 2u: { return edges(p); }
        case 3u: { return highPass(p); }
        default: { return lowPass(p); }
    }
}
