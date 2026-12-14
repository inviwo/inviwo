@group(0) @binding(0) var<uniform> dataToClip: mat4x4f;
struct Vertex {
    @builtin(position) clip: vec4f,
    @location(0) coord: vec3f,
}

@vertex fn vertex(@location(0) position: vec3f, @location(1) color: vec4f) -> Vertex {
    let p = dataToClip * vec4f(position,1.0);
    return Vertex(vec4f(p.x, -p.y, 0.5 * (p.z + p.w), p.w), color.xyz);
}

@fragment fn fragment(v: Vertex) -> @location(0) vec4f {
    return vec4f(v.coord,1.0);
}
