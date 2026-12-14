struct Parameters {
    threshold: f32,
    comparison: u32,
    padding: vec2u,
}

fn evaluate(p: vec3u) -> vec4f {
    let value = load0(p).x;
    let t = params.threshold;
    var keep = false;
    switch params.comparison {
        case 0u: { keep = value > t; }
        case 1u: { keep = value >= t; }
        case 2u: { keep = value < t; }
        case 3u: { keep = value <= t; }
        case 4u: { keep = value == t; }
        default: { keep = value != t; }
    }
    return vec4f(select(0.0, 1.0, keep));
}
