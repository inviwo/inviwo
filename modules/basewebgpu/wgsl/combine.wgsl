struct Params {
    channels: vec4u,
    alpha: f32,
    useAlpha: u32,
    padding: vec2u,
}
@group(0) @binding(0) var<uniform> params: Params;
@group(0) @binding(1) var inputR: texture_2d<f32>;
@group(0) @binding(2) var inputG: texture_2d<f32>;
@group(0) @binding(3) var inputB: texture_2d<f32>;
@group(0) @binding(4) var inputA: texture_2d<f32>;

fn channel(v: vec4f, c: u32) -> f32 {
    return array(v.x, v.y, v.z, v.w, 0.0, 1.0)[c];
}

@fragment fn fragment(@builtin(position) position: vec4f) -> @location(0) vec4f {
    let p = vec2i(position.xy);
    var a = params.alpha;
    if (params.useAlpha != 0u) {
        a = channel(textureLoad(inputA,p,0),params.channels.a);
    }
    return vec4f(channel(textureLoad(inputR,p,0),params.channels.r),
                 channel(textureLoad(inputG,p,0),params.channels.g),
                 channel(textureLoad(inputB,p,0),params.channels.b), a);
}
