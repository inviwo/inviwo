@group(0) @binding(0) var<uniform> clipToData: mat4x4f;
@group(0) @binding(1) var front: texture_2d<f32>;
@group(0) @binding(2) var depth: texture_depth_2d;
@group(0) @binding(3) var back: texture_2d<f32>;

struct Result {
    @location(0) color: vec4f,
    @builtin(frag_depth) z: f32,
}

@fragment fn fragment(@builtin(position) pos: vec4f) -> Result {
    let p = vec2i(pos.xy);
    let entry = textureLoad(front, p, 0);
    if (entry.a > 0.0 || textureLoad(back, p, 0).a == 0.0) {
        return Result(entry, textureLoad(depth,p,0));
    }
    // A visible back face without an entry was clipped by the camera's near plane.
    let xy = 2.0 * pos.xy / vec2f(textureDimensions(front)) - 1.0;
    let q = clipToData * vec4f(xy,-1.0,1.0);
    return Result(vec4f(q.xyz/q.w,1.0),0.0);
}
