@group(0) @binding(1) var source: texture_2d<f32>;

@fragment fn fragment(@builtin(position) pos: vec4f) -> @location(0) vec4f {
    let v = textureLoad(source, vec2i(pos.xy), 0);
    return vec4f(1.0 - v.rgb, v.a);
}
