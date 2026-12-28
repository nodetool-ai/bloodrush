#include <metal_stdlib>
using namespace metal;

constant uint MAX_LIGHTS = 32;
constant uint MAX_ATLASES = 32;

// Matches game2d_copy_quads 28-float (112-byte) stride byte-for-byte.
struct QuadInstance {
    float4 screen01; // sx0, sy0, sx1, sy1 (0=TL, 1=BL)
    float4 screen23; // sx2, sy2, sx3, sy3 (2=BR, 3=TR)
    float4 world01;  // wx0, wy0, wx1, wy1
    float4 world23;  // wx2, wy2, wx3, wy3
    float4 uvRect;   // u0, v0, u1, v1 (pre-resolved SpriteFrame + flip)
    float4 color;    // r, g, b, a (linear tint * opacity)
    float4 meta;     // x: atlas_id (< 0 = untextured solid), y: flags (1=unlit, 2=additive)
};

// Matches game2d_copy_lights 8-float (32-byte) stride byte-for-byte.
struct Light2D {
    float4 geom;  // x, y, radius, falloff
    float4 color; // r, g, b, intensity
};

struct FrameUniforms {
    float4 viewportAndCounts; // x: playfieldW, y: playfieldH, z: lightCount, w: atlasCount
    float4 ambient;           // r, g, b, 1.0
    float4 clearColor;        // r, g, b, a
    Light2D lights[MAX_LIGHTS];
};

struct VertexOut {
    float4 position [[position]];
    float2 uv;
    float2 worldPos;
    float4 color;
    int atlasId [[flat]];
    uint flags [[flat]];
};

vertex float4 clearStageVertex(uint vid [[vertex_id]]) {
    float2 pos = float2((vid == 1) ? 3.0 : -1.0, (vid == 2) ? 3.0 : -1.0);
    return float4(pos, 0.0, 1.0);
}

fragment float4 clearStageFragment(constant FrameUniforms &u [[buffer(1)]]) {
    return float4(u.clearColor.rgb, 1.0);
}

vertex VertexOut spriteVertex(
    uint vid [[vertex_id]],
    uint iid [[instance_id]],
    device const QuadInstance *quads [[buffer(0)]],
    constant FrameUniforms &u [[buffer(1)]]
) {
    constexpr uint kCorner[6] = { 0, 1, 2, 0, 2, 3 };
    const uint c = kCorner[vid];
    const QuadInstance q = quads[iid];

    float2 screenPos;
    float2 worldPos;
    float2 uv;
    if (c == 0) {
        screenPos = q.screen01.xy; worldPos = q.world01.xy; uv = float2(q.uvRect.x, q.uvRect.y);
    } else if (c == 1) {
        screenPos = q.screen01.zw; worldPos = q.world01.zw; uv = float2(q.uvRect.x, q.uvRect.w);
    } else if (c == 2) {
        screenPos = q.screen23.xy; worldPos = q.world23.xy; uv = float2(q.uvRect.z, q.uvRect.w);
    } else {
        screenPos = q.screen23.zw; worldPos = q.world23.zw; uv = float2(q.uvRect.z, q.uvRect.y);
    }

    float2 vp = max(u.viewportAndCounts.xy, float2(1.0));
    float2 ndc = float2((screenPos.x / vp.x) * 2.0 - 1.0, 1.0 - (screenPos.y / vp.y) * 2.0);

    VertexOut out;
    out.position = float4(ndc, 0.0, 1.0);
    out.uv = uv;
    out.worldPos = worldPos;
    out.color = q.color;
    out.atlasId = (q.meta.x < -0.5) ? -1 : int(rint(q.meta.x));
    out.flags = uint(rint(q.meta.y));
    return out;
}

fragment float4 spriteFragment(
    VertexOut in [[stage_in]],
    constant FrameUniforms &u [[buffer(1)]],
    array<texture2d<float>, MAX_ATLASES> atlases [[texture(0)]]
) {
    constexpr sampler nearestSampler(address::clamp_to_edge, filter::nearest);

    float4 texel = float4(1.0);
    int atlasCount = int(u.viewportAndCounts.w);
    if (in.atlasId >= 0 && in.atlasId < atlasCount && in.atlasId < int(MAX_ATLASES)) {
        texel = atlases[in.atlasId].sample(nearestSampler, in.uv);
    }

    float4 col = float4(texel.rgb * in.color.rgb, texel.a * in.color.a);
    if (col.a <= 0.001) {
        discard_fragment();
    }

    if ((in.flags & 1u) == 0u) {
        float3 lit = u.ambient.rgb;
        uint lightCount = min(uint(u.viewportAndCounts.z), MAX_LIGHTS);
        for (uint i = 0; i < lightCount; ++i) {
            Light2D l = u.lights[i];
            float radius = l.geom.z;
            float intensity = l.color.w;
            if (radius <= 0.0 || intensity <= 0.0) { continue; }
            float dist = length(in.worldPos - l.geom.xy);
            if (dist >= radius) { continue; }
            float lin = max(0.0, 1.0 - dist / radius);
            float falloff = l.geom.w;
            float att = (falloff == 1.0) ? lin : pow(lin, falloff);
            lit += l.color.rgb * (intensity * att);
        }
        col.rgb *= clamp(lit, 0.0, 1.0);
    }

    return col;
}
