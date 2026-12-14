struct Result {
    @location(0) color: vec4f,
    @location(1) picking: vec4f,
    @builtin(frag_depth) depth: f32,
}

// An unconnected pane is visible but has no selectable geometry.
@fragment fn fragment(@builtin(position) pos: vec4f) -> Result {
    var bits = u32(pos.x) + 65537u * u32(pos.y);
    bits = (bits ^ (bits >> 16u)) * 0x7feb352du;
    bits = (bits ^ (bits >> 15u)) * 0x846ca68bu;
    let shade = f32(bits & 255u) / 255.0;
    return Result(vec4f(vec3f(shade), 1.0), vec4f(0), 1.0);
}
