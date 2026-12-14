struct Parameters {
    maps: vec4f,
    wrapping: vec3u,
    linear: u32,
}

fn wrap(i: i32, size: i32, mode: u32) -> u32 {
    if (mode == 1u) { return u32((i + size) % size); }
    // A trilinear footprint within [0,1] needs at most one texel beyond either
    // boundary. Mirrored repeat and clamp both replicate the boundary there.
    return u32(clamp(i, 0, size - 1));
}

fn fetch(q: vec3i, dims: vec3i) -> vec4f {
    return load1(vec3u(wrap(q.x, dims.x, params.wrapping.x),
                       wrap(q.y, dims.y, params.wrapping.y),
                       wrap(q.z, dims.z, params.wrapping.z)));
}

fn sampleSecond(p: vec3u) -> vec4f {
    let dims = textureDimensions(input1);
    let extent = textureDimensions(input0);
    if (all(extent == dims)) { return load1(p); }
    let pos = (vec3f(p) + 0.5) * vec3f(dims) / vec3f(extent);
    if (params.linear == 0u) { return load1(min(vec3u(pos), dims - 1u)); }
    let q = vec3i(floor(pos - 0.5));
    let f = fract(pos - 0.5);
    let d = vec3i(dims);
    let a = mix(fetch(q, d), fetch(q + vec3i(1,0,0), d), f.x);
    let b = mix(fetch(q + vec3i(0,1,0), d), fetch(q + vec3i(1,1,0), d), f.x);
    let c = mix(fetch(q + vec3i(0,0,1), d), fetch(q + vec3i(1,0,1), d), f.x);
    let e = mix(fetch(q + vec3i(0,1,1), d), fetch(q + vec3i(1,1,1), d), f.x);
    return mix(mix(a, b, f.y), mix(c, e, f.y), f.z);
}

fn evaluate(p: vec3u) -> vec4f {
    let a = load0(p) * params.maps.x + params.maps.y;
    let b = sampleSecond(p) * params.maps.z + params.maps.w;
    return (a - b + 1.0) * 0.5;
}
