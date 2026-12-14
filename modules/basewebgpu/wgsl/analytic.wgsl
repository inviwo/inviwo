fn getRay(pos: vec2f) -> Ray {
    // Inviwo stores the bottom row first. The camera uses clip z in [-1,1].
    let ndc = 2.0 * pos.xy / params.viewport - 1.0;
    let nearH = params.clipToTexture * vec4f(ndc, -1.0, 1.0);
    let farH = params.clipToTexture * vec4f(ndc, 1.0, 1.0);
    let origin = nearH.xyz / nearH.w;
    let delta = farH.xyz / farH.w - origin;
    var enter = 0.0;
    var exit = 1.0;
    let miss = Ray(vec3f(0.0), vec3f(0.0));
    for (var axis = 0u; axis < 3u; axis++) {
        if (abs(delta[axis]) < 1e-8) {
            if (origin[axis] < 0.0 || origin[axis] > 1.0) { return miss; }
        } else {
            let a = -origin[axis] / delta[axis];
            let b = (1.0 - origin[axis]) / delta[axis];
            enter = max(enter, min(a,b));
            exit = min(exit, max(a,b));
        }
    }
    if (enter >= exit) { return miss; }
    return Ray(origin + enter * delta, delta * (exit - enter));
}
