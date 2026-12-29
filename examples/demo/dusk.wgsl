// Post-process in normalized screen coordinates, after engine effects.
fn customShader(color: vec3<f32>, uv: vec2<f32>, time: f32) -> vec3<f32> {
    let offset = uv - 0.5;
    let vignette = 1.0 - 0.64 * dot(offset, offset);
    let fringe = readScene(tex0, uv + offset * 0.009);
    var out = color;
    out.r = mix(out.r, fringe.r, 0.25);
    return out * vignette * vec3<f32>(1.12, 0.97, 0.9);
}
