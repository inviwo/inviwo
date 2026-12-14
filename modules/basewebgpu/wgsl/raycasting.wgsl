struct Parameters {
    clipToTexture: mat4x4f,
    textureToClip: mat4x4f,
    viewport: vec2f,
    scale: f32,
    offset: f32,
    samplingRate: f32,
    channel: u32,
    linear: u32,
    padding: u32,
}
@group(0) @binding(0) var<uniform> params: Parameters;
@group(0) @binding(1) var volume: texture_3d<f32>;
@group(0) @binding(2) var lookup: texture_2d<f32>;

struct Result {
    @location(0) color: vec4f,
    @builtin(frag_depth) depth: f32,
}

fn voxel(p: vec3i, dims: vec3i) -> f32 {
    if (params.channel >= 4u) { return f32(params.channel - 4u); }
    let q = clamp(p, vec3i(0), dims - 1);
    return textureLoad(volume, q, 0)[params.channel];
}

// Explicit interpolation also works on devices without float32-filterable.
fn sampleVolume(p: vec3f, dims: vec3i) -> f32 {
    let pos = p * vec3f(dims);
    if (params.linear == 0u) { return voxel(vec3i(pos), dims); }
    let base = vec3i(floor(pos - 0.5));
    let f = fract(pos - 0.5);
    let a = mix(voxel(base, dims), voxel(base+vec3i(1,0,0), dims), f.x);
    let b = mix(voxel(base+vec3i(0,1,0), dims), voxel(base+vec3i(1,1,0), dims), f.x);
    let c = mix(voxel(base+vec3i(0,0,1), dims), voxel(base+vec3i(1,0,1), dims), f.x);
    let d = mix(voxel(base+vec3i(0,1,1), dims), voxel(base+vec3i(1,1,1), dims), f.x);
    return mix(mix(a, b, f.y), mix(c, d, f.y), f.z);
}

fn classify(v: f32) -> vec4f {
    let n = i32(textureDimensions(lookup).x) - 1;
    let x = clamp(v * params.scale + params.offset, 0.0, 1.0) * f32(n);
    let a = textureLoad(lookup, vec2i(i32(x),0), 0);
    let b = textureLoad(lookup, vec2i(min(i32(x)+1,n),0), 0);
    return mix(a, b, fract(x));
}

struct Ray {
    origin: vec3f,
    delta: vec3f,
}

@fragment fn fragment(@builtin(position) pos: vec4f) -> Result {
    var result = Result(vec4f(0.0), 1.0);
    let segment = getRay(pos.xy);
    let ray = segment.delta;
    if (dot(ray, ray) < 1e-14) { return result; }
    let dims = vec3i(textureDimensions(volume));
    let count = u32(clamp(ceil(length(ray * vec3f(dims)) * params.samplingRate), 1.0, 4096.0));
    let step = ray / f32(count);
    let start = segment.origin + 0.5 * step;
    for (var i = 0u; i < count; i++) {
        let q = start + f32(i) * step;
        let sampleColor = classify(sampleVolume(q, dims));
        let alpha = 1.0 - pow(1.0 - clamp(sampleColor.a, 0.0, 1.0), length(step) * 150.0);
        if (alpha <= 0.0) { continue; }
        if (result.color.a == 0.0) {
            let clip = params.textureToClip * vec4f(q, 1.0);
            result.depth = clamp(0.5 * (clip.z / clip.w + 1.0), 0.0, 1.0);
        }
        result.color += (1.0 - result.color.a) * vec4f(sampleColor.rgb * alpha, alpha);
        if (result.color.a >= 0.995) { break; }
    }
    return result;
}
