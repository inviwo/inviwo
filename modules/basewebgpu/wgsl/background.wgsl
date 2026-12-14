struct Parameters {
    color1: vec4f,
    color2: vec4f,
    size: vec2f,
    cell: vec2u,
    style: u32,
    mode: u32,
    hasImage: u32,
    padding: u32,
    channels: vec4u,
}
@group(0) @binding(0) var<uniform> params: Parameters;
@group(0) @binding(1) var image: texture_2d<f32>;

@fragment fn fragment(@builtin(position) pos: vec4f) -> @location(0) vec4f {
    let uv = pos.xy / params.size;
    var weight = 1.0;
    switch params.style {
        case 0u: { weight = uv.y; }
        case 1u: { weight = uv.x; }
        case 2u: { weight = 1.0 - distance(uv,vec2f(0.5)) / sqrt(0.5); }
        case 4u: {
            let tile = vec2u(vec2f(pos.x, params.size.y - pos.y)) / params.cell;
            weight = select(0.0, 1.0, (tile.x + tile.y) % 2u == 0u);
        }
        default: {}
    }
    let bg = mix(params.color2, params.color1, weight);
    let premultiplied = vec4f(bg.rgb * bg.a, bg.a);
    if (params.hasImage == 0u) { return premultiplied; }
    let v = textureLoad(image, vec2i(pos.xy), 0);
    let values = array(v.r, v.g, v.b, v.a, 0.0, 1.0);
    let ch = params.channels;
    let color = vec4f(values[ch.r], values[ch.g], values[ch.b], values[ch.a]);
    if (params.mode == 1u) { return mix(premultiplied, color, color.a); }
    return color + premultiplied * (1.0 - color.a);
}
