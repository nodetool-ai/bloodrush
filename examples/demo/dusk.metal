// Post-process in normalized screen coordinates, after engine effects.
float3 customShader(float3 color, float2 uv, float time, Image scene) {
    float2 offset = uv - 0.5;
    float vignette = 1.0 - 0.64 * dot(offset, offset);
    float3 fringe = readScene(scene, uv + offset * 0.009);
    color.r = mix(color.r, fringe.r, 0.25);
    return color * vignette * float3(1.12, 0.97, 0.9);
}
