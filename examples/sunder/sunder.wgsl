// One ordered batch of painted sprites, type, distance fields and emissive
// effects. RGB is premultiplied. Additive light contributes zero coverage.
struct SpriteOut {
    @builtin(position) position: vec4<f32>,
    @location(0) local: vec2<f32>,
    @location(1) color: vec4<f32>,
    @location(2) @interpolate(flat) mat: vec3<f32>,
    @location(3) @interpolate(flat) size: vec2<f32>,
}

fn spin(p: vec2<f32>, a: f32) -> vec2<f32> {
    let ca = cos(a);
    let sa = sin(a);
    return vec2<f32>(p.x * ca - p.y * sa, p.y * ca + p.x * sa);
}

fn spriteVec4(idx: u32) -> vec4<f32> {
    return vec4<f32>(
        bitcast<f32>(triWords[idx]),
        bitcast<f32>(triWords[idx + 1u]),
        bitcast<f32>(triWords[idx + 2u]),
        bitcast<f32>(triWords[idx + 3u]),
    );
}

@vertex fn spriteVertex(@builtin(vertex_index) v: u32, @builtin(instance_index) i: u32) -> SpriteOut {
    var corners = array<vec2<f32>, 6>(
        vec2<f32>(-1.0, -1.0), vec2<f32>(1.0, -1.0), vec2<f32>(-1.0, 1.0),
        vec2<f32>(1.0, -1.0), vec2<f32>(1.0, 1.0), vec2<f32>(-1.0, 1.0),
    );
    let base = i * 16u;
    let rect = spriteVec4(base);
    let mat = spriteVec4(base + 4u);
    let tint = spriteVec4(base + 8u);
    let cam = spriteVec4(base + 12u);
    let local = corners[v];
    let p = rect.xy + spin(local * rect.zw * 0.5, mat.x);
    let ndc = (spin(p - vec2<f32>(800.0, 450.0), cam.w) * cam.z + cam.xy) / vec2<f32>(800.0, -450.0);
    var out: SpriteOut;
    out.position = vec4<f32>(ndc, 0.0, 1.0);
    out.local = local;
    out.color = tint;
    out.mat = mat.yzw;
    out.size = abs(rect.zw);
    return out;
}

fn hash21(p: vec2<f32>) -> f32 {
    var p3 = fract(p.xyx * vec3<f32>(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

fn noise2(p: vec2<f32>) -> f32 {
    let id = floor(p);
    var f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(
        mix(hash21(id), hash21(id + vec2<f32>(1.0, 0.0)), f.x),
        mix(hash21(id + vec2<f32>(0.0, 1.0)), hash21(id + vec2<f32>(1.0, 1.0)), f.x),
        f.y,
    );
}

fn fillAA(d: f32, aa: f32) -> f32 { return 1.0 - smoothstep(-aa, aa, d); }
fn band(r: f32, rad: f32, w: f32, aa: f32) -> f32 { return fillAA(abs(r - rad) - w, aa); }

fn sky(uv: vec2<f32>, time: f32, phase: f32, focus: f32, title: f32) -> vec3<f32> {
    let p = (uv - vec2<f32>(0.50 + 0.122 * title, 0.345)) * vec2<f32>(1.7778, 1.0);
    let r = length(p);
    let a = atan2(p.y, p.x);
    var st = uv;
    let w = (1.0 - smoothstep(0.2, 0.5, abs(uv.x - 0.5))) * (1.0 - smoothstep(0.3, 0.8, uv.y));
    st.x += 0.018 * w * sin(time * 0.27 + uv.y * 8.0);
    st.y += 0.005 * w * sin(uv.x * 15.0 + time * 0.4);
    var col = textureSampleLevel(tex0, linearClamp, st, 0.0).rgb;
    let dawn = clamp(-phase, 0.0, 1.0);
    let lum = dot(col, vec3<f32>(0.26, 0.64, 0.10));
    var blue = mix(vec3<f32>(0.018, 0.035, 0.16), vec3<f32>(0.35, 0.76, 0.98), lum * lum);
    blue += pow(max(lum, 0.0), 6.0) * vec3<f32>(0.45, 0.32, 0.27);
    var fire = mix(vec3<f32>(0.065, 0.028, 0.12), vec3<f32>(0.98, 0.19, 0.09), lum * lum);
    fire += pow(max(lum, 0.0), 6.0) * vec3<f32>(0.21, 0.56, 0.18);
    col = mix(mix(col, blue, clamp(phase, 0.0, 1.0)), fire, clamp(phase - 1.0, 0.0, 1.0));
    let sun = mix(vec3<f32>(1.0, 0.70, 0.38), vec3<f32>(0.48, 0.88, 1.0), clamp(1.0 - abs(phase - 1.0), 0.0, 1.0));
    let radius = 0.131 + title * 0.048;
    let d = r - radius;
    let rays = 0.6 + 0.35 * noise2(vec2<f32>(a * 80.0, time * 0.6)) + 0.28 * sin(a * 13.0 - time * 0.13);
    col += sun * (0.10 * rays * exp(-abs(d) * 4.0) + 0.48 * exp(-abs(d) * 25.0));
    let clouds = noise2(st * vec2<f32>(4.0, 22.0) - vec2<f32>(time * 0.08, 0.0)) * 0.6 + noise2(st * vec2<f32>(14.0, 72.0)) * 0.4;
    let horizon = smoothstep(0.38, 0.57, st.y + clouds * 0.083);
    var disk = mix(vec3<f32>(0.055, 0.058, 0.116), vec3<f32>(0.33, 0.145, 0.164), r / radius * 0.42 + clouds * 0.16);
    disk += sun * pow(clamp(r / radius, 0.0, 1.0), 9.0) * 0.24;
    col = mix(col, mix(disk, vec3<f32>(1.0, 0.96, 0.78), dawn), fillAA(d, 0.0009) * (1.0 - horizon));
    col += (sun + 0.25) * (band(d, 0.0, 0.0016, 0.0007) + 0.4 * band(d, 0.016, 0.0005, 0.00055)
        + 0.2 * band(d, 0.023, 0.0005, 0.0006) + 0.85 * exp(-abs(d) * 180.0) * rays) * (1.0 - horizon);
    col += (sun + 0.15) * pow(clamp(1.0 - abs(d) * 16.0, 0.0, 1.0), 4.0) * pow(clamp(-p.y * 5.2, 0.0, 1.0), 5.0);
    let shaft = uv.x + uv.y * 0.42 + time * 0.012;
    let ray = pow(clamp(0.51 + 0.28 * sin(shaft * 48.0) + 0.22 * sin(shaft * 129.0), 0.0, 1.0), 4.0);
    col += sun * ray * 0.08 * (1.0 - uv.y);
    col *= 1.0 - 0.46 * smoothstep(0.35, 0.78, length(uv - 0.5));
    col *= 1.0 - 0.27 * smoothstep(0.52, 0.96, uv.y);
    col = mix(col, col * vec3<f32>(0.34, 0.54, 0.70), focus);
    return col;
}

@fragment fn spriteFragment(v: SpriteOut) -> @location(0) vec4<f32> {
    let p = v.local;
    let uv = p * 0.5 + 0.5;
    let r = length(p);
    let aa = max(0.0001, fwidth(r) * 0.7);
    let ddxUV = dpdx(uv);
    let ddyUV = dpdy(uv);
    let kind = i32(v.mat.x);
    let t = frame2d.u[0].z;
    let f = v.mat.z;
    var c = vec4<f32>(1.0);
    if (kind == 0) {
        return vec4<f32>(sky(uv, t, frame2d.u[2].w, frame2d.u[3].w, f) * v.color.rgb, 1.0);
    }
    if (kind < 4) {
        if (kind == 1) { c = textureSampleGrad(tex1, linearClamp, uv, ddxUV, ddyUV); }
        if (kind == 2) { c = textureSampleGrad(tex2, linearClamp, uv, ddxUV, ddyUV); }
        if (kind == 3) { c = textureSampleGrad(tex3, linearClamp, uv, ddxUV, ddyUV); }
        if (f < 0.0) {
            let l = dot(c.rgb, vec3<f32>(0.26, 0.65, 0.09));
            c = vec4<f32>(vec3<f32>(0.46 + smoothstep(0.49, 0.54, l) * 15.0) * c.a, c.a);
        } else {
            c = vec4<f32>(c.rgb + f * c.a, c.a);
        }
    } else if (kind == 4) {
        let at = vec2<f32>(f - floor(f / 16.0) * 16.0, floor(f / 16.0));
        c = textureSampleGrad(tex4, linearClamp, (at + uv) / vec2<f32>(16.0, 12.0), ddxUV / vec2<f32>(16.0, 12.0), ddyUV / vec2<f32>(16.0, 12.0));
    } else if (kind == 6) {
        c *= fillAA(r - 0.96, aa);
    } else if (kind == 7) {
        c *= pow(clamp(1.0 - r, 0.0, 1.0), 3.0);
    } else if (kind == 8) {
        c *= band(r, 1.0 - f - 0.01, f, aa);
    } else if (kind == 9) {
        let q = sqrt(abs(p));
        c *= fillAA(q.x + q.y - 1.0, aa * 1.35);
    } else if (kind == 10) {
        c *= fillAA(abs(p.x) + abs(p.y) - 0.98, aa);
    } else if (kind == 11) {
        c *= fillAA(abs(p.y) - (1.0 - uv.x), aa);
    } else if (kind == 12) {
        let d = length(vec2<f32>(p.x * 1.15, p.y));
        var rgb = mix(vec3<f32>(0.22, 0.012, 0.07), vec3<f32>(1.0, 0.09, 0.015), fillAA(d - 0.76, aa));
        rgb += vec3<f32>(1.0, 0.89, 0.52) * fillAA(d - 0.46, aa);
        c = vec4<f32>(rgb, 1.0) * fillAA(d - 0.95, aa);
    } else if (kind == 13) {
        let a = atan2(p.y, p.x);
        let q = spin(p, t * 1.35);
        let diamond = abs(q.x) + abs(q.y);
        let marks = pow(abs(cos(a * 6.0 + t)), 42.0);
        var b = band(r, 0.65, 0.021, aa) + band(r, 0.80, 0.009, aa) + marks * band(r, 0.80, 0.069, aa);
        b += band(diamond, 0.77, 0.019, aa);
        let disk = fillAA(r - 0.66, aa);
        var hot = vec3<f32>(1.0, 0.12, 0.02);
        var lit = vec3<f32>(1.0, 0.76, 0.34);
        if (f < 0.0) { hot = vec3<f32>(0.01, 0.85, 0.86); lit = vec3<f32>(0.65, 1.0, 1.0); }
        var ink = vec3<f32>(0.075, 0.012, 0.058) + hot * 0.35;
        ink = mix(ink, hot, smoothstep(0.16, 0.59, r));
        ink += lit * band(r, 0.52, 0.014, aa);
        ink += hot * 0.57 * (1.0 - smoothstep(0.17, 0.48, r));
        let gem = abs(p.x) * 1.58 + abs(p.y);
        ink = mix(ink, vec3<f32>(1.0, 0.985, 0.79), fillAA(gem - 0.41, aa));
        if (abs(f) > 1.5) { ink *= 1.0 - 0.89 * fillAA(gem - 0.20, aa); }
        c = vec4<f32>(ink * disk + lit * b, clamp(disk + b, 0.0, 1.0));
    } else if (kind == 14) {
        c *= pow(max(1.0 - uv.y, 0.0), f);
    } else if (kind == 15) {
        let x = uv.x * v.size.x * 0.012;
        let fire = noise2(vec2<f32>(x * 1.3 - t * 16.0, p.y * 11.0 + t)) + 0.48 * noise2(vec2<f32>(x * 5.0 - t * 33.0, p.y * 33.0));
        let d = abs(p.y + 0.055 * sin(x * 3.0 - t * 36.0)) - 0.16 * fire;
        c *= clamp((1.0 - abs(p.y)) * fire * 1.3, 0.0, 1.0) + fillAA(d - 0.31, 0.05);
        c = vec4<f32>(c.rgb + vec3<f32>(1.0, 0.86, 0.43) * fillAA(d - 0.13, 0.055), c.a);
    } else if (kind == 16) {
        let a = atan2(p.y, p.x);
        let s = hash21(vec2<f32>(floor(a * 185.0), floor(t * 28.0)));
        c *= clamp(s * 3.0 - 2.0, 0.0, 1.0) * smoothstep(0.28 + 0.4 * s, 1.3, r);
    } else if (kind == 17) {
        var n = noise2(vec2<f32>(uv.x * 9.0, f)) - 0.5;
        n += 0.33 * (noise2(vec2<f32>(uv.x * 43.0, f)) - 0.5);
        n += 0.14 * (noise2(vec2<f32>(uv.x * 120.0, f)) - 0.5);
        let d = abs(p.y - n * (1.0 - p.x * p.x));
        c *= (fillAA(d - 0.021, 0.024) + 0.4 * exp(-d * 12.0)) * (1.0 - p.x * p.x);
    } else if (kind == 18) {
        let a = fract(atan2(p.y, p.x) / 6.283185 + 0.25);
        c *= band(r, 0.95, 0.023, aa) * select(0.18, 1.0, a < f);
    } else if (kind == 19) {
        c *= smoothstep(0.55, 1.22, r);
    }
    c *= v.color.a;
    return vec4<f32>(c.rgb * v.color.rgb, c.a * (1.0 - v.mat.y));
}

fn customShader(cin: vec3<f32>, uv: vec2<f32>, t: f32) -> vec3<f32> {
    var c = cin;
    let p = uv - 0.5;
    let fringe = 0.004 * p * dot(p, p);
    c.r += 0.32 * (readScene(tex0, uv + fringe).r - readScene(tex0, uv).r);
    c.b += 0.32 * (readScene(tex0, uv - fringe).b - readScene(tex0, uv).b);
    c = clamp((c - 0.39) * 1.065 + 0.39, vec3<f32>(0.0), vec3<f32>(1.0));
    let grain = hash21(floor(uv * vec2<f32>(1600.0, 900.0)) + floor(t * 24.0));
    return c + 0.024 * (grain - 0.5);
}
