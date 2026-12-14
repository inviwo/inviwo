struct Params {
    channelsA: vec4u,
    channelsB: vec4u,
    mode: u32,
    weight: f32,
    saturateResult: u32,
}
@group(0) @binding(0) var<uniform> params: Params;
@group(0) @binding(1) var colorsA: texture_2d<f32>;
@group(0) @binding(2) var depthsA: texture_depth_2d;
@group(0) @binding(3) var idsA: texture_2d<f32>;
@group(0) @binding(4) var colorsB: texture_2d<f32>;
@group(0) @binding(5) var depthsB: texture_depth_2d;
@group(0) @binding(6) var idsB: texture_2d<f32>;

struct Result {
    @location(0) color: vec4f,
    @location(1) picking: vec4f,
    @builtin(frag_depth) depth: f32,
}

fn swizzle(v: vec4f, ch: vec4u) -> vec4f {
    let values = array(v.r, v.g, v.b, v.a, 0.0, 1.0);
    return vec4f(values[ch.r], values[ch.g], values[ch.b], values[ch.a]);
}

fn blend(a: vec4f, b: vec4f) -> vec4f {
    let alpha = max(a.a,b.a);
    switch params.mode {
        case 0u: { return mix(a,b,params.weight); }
        case 1u: { return vec4f(mix(a.rgb*a.a,b.rgb,b.a),b.a+(1.0-b.a)*a.a); }
        case 2u: { return vec4f(a.rgb*b.rgb,alpha); }
        case 3u: { return vec4f(1.0-(1.0-saturate(a.rgb))*(1.0-saturate(b.rgb)),alpha); }
        case 4u, 5u: {
            let x = saturate(a.rgb);
            let y = saturate(b.rgb);
            let low = 2.0*x*y;
            let high = 1.0-2.0*(1.0-x)*(1.0-y);
            let control = select(a.rgb,b.rgb,params.mode==5u);
            return vec4f(select(high,low,control<vec3f(0.5)),alpha);
        }
        case 6u: { return vec4f(a.rgb/b.rgb,alpha); }
        case 7u: { return vec4f(a.rgb+b.rgb,alpha); }
        case 8u: { return vec4f(a.rgb-b.rgb,alpha); }
        case 9u: { return vec4f(abs(a.rgb-b.rgb),alpha); }
        case 10u: { return vec4f(min(a.rgb,b.rgb),alpha); }
        default: { return vec4f(max(a.rgb,b.rgb),alpha); }
    }
}

@fragment fn fragment(@builtin(position) pos: vec4f) -> Result {
    let p = vec2i(pos.xy);
    let a = swizzle(textureLoad(colorsA,p,0),params.channelsA);
    let b = swizzle(textureLoad(colorsB,p,0),params.channelsB);
    let za = textureLoad(depthsA,p,0);
    let zb = textureLoad(depthsB,p,0);
    let ia = textureLoad(idsA,p,0);
    let ib = textureLoad(idsB,p,0);
    if (params.mode==12u) {
        // The second image wins depth ties, matching the GL compositor.
        let front = select(a,b,zb<=za);
        let back = select(b,a,zb<=za);
        var id = select(ia,ib,zb<=za);
        if (id.a==0.0) {
            id = select(vec4f(0.0),select(ib,ia,zb<=za),front.a<0.95);
        }
        let color = vec4f(mix(back.rgb,front.rgb,front.a),front.a+back.a*(1.0-front.a));
        return Result(color,id,min(za,zb));
    }
    let color = blend(a,b);
    return Result(select(color,saturate(color),params.saturateResult!=0u),
                  select(ib,ia,ia.a>0.0),min(za,zb));
}
