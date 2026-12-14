struct Params {
    channels: vec4u,
    operation: u32,
    channel: u32,
    comparison: u32,
    padding: u32,
    weights: vec3f,
    exponent: f32,
    threshold: f32,
    scale: f32,
    offset: f32,
    padding2: f32,
}
@group(0) @binding(0) var<uniform> params: Params;
@group(0) @binding(1) var image: texture_2d<f32>;
@group(0) @binding(2) var lookup: texture_2d<f32>;

fn compare(value: f32) -> bool {
    switch params.comparison {
        case 0u: { return value > params.threshold; }
        case 1u: { return value >= params.threshold; }
        case 2u: { return value < params.threshold; }
        default: { return value <= params.threshold; }
    }
}

@fragment fn fragment(@builtin(position) pos: vec4f) -> @location(0) vec4f {
    let v = textureLoad(image,vec2i(pos.xy),0);
    let values = array(v.r,v.g,v.b,v.a,0.0,1.0);
    let ch = params.channels;
    let color = vec4f(values[ch.r],values[ch.g],values[ch.b],values[ch.a]);
    let value = color[params.channel];
    switch params.operation {
        case 0u: {
            return vec4f(vec3f(dot(color.rgb,params.weights)),color.a);
        }
        case 1u: {
            // Operate on stored RGB so that the original swizzle is applied only once.
            return vec4f(pow(v.rgb,vec3f(params.exponent)),v.a);
        }
        case 2u: { return vec4f(select(0.0,1.0,compare(value))); }
        case 3u: {
            let last = i32(textureDimensions(lookup).x)-1;
            let x = clamp(value*params.scale+params.offset,0.0,1.0)*f32(last);
            let a = textureLoad(lookup,vec2i(i32(x),0),0);
            let b = textureLoad(lookup,vec2i(min(i32(x)+1,last),0),0);
            return mix(a,b,fract(x));
        }
        default: { return vec4f(vec3f(value),1.0); }
    }
}
