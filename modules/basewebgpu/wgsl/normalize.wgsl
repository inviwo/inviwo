struct Params {
    minimum: vec4f,
    reciprocal: vec4f,
    bytes: u32,
    signedOutput: u32,
    preserveAlpha: u32,
    padding: u32,
}
@group(0) @binding(0) var<uniform> params: Params;
@group(0) @binding(1) var image: texture_2d<f32>;

@fragment fn fragment(@builtin(position) pos: vec4f) -> @location(0) vec4f {
    // Work on stored components. The output retains the original swizzle.
    let sample = textureLoad(image, vec2i(pos.xy), 0);
    let value = select(sample, round(sample * 255.0), params.bytes != 0u);
    let finite = (bitcast<vec4u>(value) & vec4u(0x7f800000u)) != vec4u(0x7f800000u);
    let scaled = clamp((value - params.minimum) * params.reciprocal, vec4f(0.0), vec4f(1.0));
    let mapped = select(scaled, 2.0 * scaled - vec4f(1.0), params.signedOutput != 0u);
    var result = select(vec4f(0.0), mapped, finite & (params.reciprocal != vec4f(0.0)));
    if (params.preserveAlpha != 0u) { result.a = sample.a; }
    return result;
}
