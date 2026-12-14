struct Params {
    dimensions: vec4f, // output size, split position, horizontal flag
    style: vec4f, // width, handle length, hover triangle size, style index
    color: vec4f,
    background: vec4f,
    hover: vec4f,
    picking: vec4f,
}
@group(0) @binding(0) var<uniform> params: Params;

struct Result {
    @location(0) color: vec4f,
    @location(1) picking: vec4f,
    @builtin(frag_depth) depth: f32,
}

// Same half-pixel antialiasing and round ends as the BaseGL splitter.
fn coverage(distance: f32, width: f32) -> f32 {
    let edge = max(0.0, 2.0 * distance - width + 1.0);
    let alpha = exp(-edge * edge);
    return select(alpha, 0.0, alpha < 0.02);
}

// Accumulate the line, outline and handle in premultiplied form.
fn over(dst: vec4f, color: vec4f, amount: f32) -> vec4f {
    let a = color.a * amount;
    return vec4f(color.rgb * a, a) + dst * (1.0 - a);
}

@fragment fn fragment(@builtin(position) pos: vec4f) -> Result {
    let size = params.dimensions.xy;
    let split = params.dimensions.z;
    let horizontal = params.dimensions.w != 0.0;
    let p = abs(select(pos.xy - size * vec2f(split, 0.5),
                       pos.yx - size.yx * vec2f(1.0 - split, 0.5), horizontal));
    let width = params.style.x;
    let halfLength = 0.5 * params.style.y;
    let triangle = params.style.z;
    let style = u32(params.style.w);
    let handleDistance = length(vec2f(p.x, max(0.0, p.y - halfLength)));
    var hit = coverage(p.x, width) > 0.0;
    var color = vec4f(0.0);
    if (style != 3u) {
        let line = select(params.background, params.color, style == 2u);
        let lineWidth = select(width, width / 3.0, style == 0u);
        color = over(color, line, coverage(p.x, lineWidth));
        if (style == 0u) {
            let border = coverage(handleDistance, width + 4.0);
            color = over(color, params.background, border);
            hit = hit || border > 0.0;
        }
        if (style < 2u) {
            let handleWidth = select(width * 0.6, width, style == 0u);
            color = over(color, params.color, coverage(handleDistance, handleWidth));
        }
    }
    let dx = p.x - 16.0;
    if (triangle > 0.0 && dx >= 0.0 && dx + 1.7320508 * p.y < 0.8660254 * triangle) {
        color = over(color, params.hover, 1.0);
        hit = true;
    }
    if (!hit) { discard; }
    return Result(vec4f(color.rgb / max(1e-8, color.a), color.a), params.picking, 0.5);
}
