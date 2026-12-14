@group(0) @binding(0) var<uniform> color: vec4f;

@vertex fn vertex(@location(0) p: vec2f) -> @builtin(position) vec4f {
    return vec4f(p.x, -p.y, 0.5, 1.0);
}

@fragment fn fragment() -> @location(0) vec4f {
    return color;
}
