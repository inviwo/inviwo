@group(0) @binding(3) var entryPoints: texture_2d<f32>;
@group(0) @binding(4) var exitPoints: texture_2d<f32>;

fn getRay(pos: vec2f) -> Ray {
    let a = textureLoad(entryPoints, vec2i(pos), 0);
    let b = textureLoad(exitPoints, vec2i(pos), 0);
    if (a.a == 0.0 || b.a == 0.0) { return Ray(vec3f(0.0), vec3f(0.0)); }
    return Ray(a.xyz, b.xyz - a.xyz);
}
