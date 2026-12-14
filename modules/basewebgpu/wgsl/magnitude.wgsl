struct Parameters {
    dimensions: vec3u,
    channels: u32,
}

fn evaluate(p: vec3u) -> vec4f {
    let v = load0(p);
    switch params.channels {
        case 1u: { return vec4f(v.x); }
        case 2u: { return vec4f(length(v.xy)); }
        case 3u: { return vec4f(length(v.xyz)); }
        default: { return vec4f(length(v)); }
    }
}
