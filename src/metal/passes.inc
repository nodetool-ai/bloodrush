// Embedded at build time. Keep Tri in sync with ui.engine.TriInst.
MSL(
using namespace metal;
struct Tri { float2 p[3]; half4 ink[3]; uint4 meta; };
struct Vertex { float4 position [[position]]; float4 color; };
vertex Vertex world(uint id [[vertex_id]], device const Tri *tris [[buffer(0)]],
                    constant float4 &frame [[buffer(1)]]) {
    uint i = id / 3, j = id % 3;
    float2 pos = tris[i].p[j] / frame.xy;
    return {float4(pos * float2(2,-2) + float2(-1,1), 0, 1), float4(tris[i].ink[j])};
}
fragment float4 paint(Vertex v [[stage_in]]) { return v.color; }
vertex float4 screen(uint id [[vertex_id]]) {
    return float4(id == 1 ? 3 : -1, id == 2 ? 3 : -1, 0, 1);
}
constexpr sampler linearClamp(address::clamp_to_edge, filter::linear);
typedef texture2d<float> Image;
float3 readScene(Image img, float2 uv) { return img.sample(linearClamp,uv).rgb; }

// Threshold before convolution to retain small emissive details.
fragment float4 bright(float4 p [[position]], Image scene [[texture(0)]],
                       constant float4 *u [[buffer(0)]]) {
    float3 c = readScene(scene,p.xy/u[0].xy);
    return float4(c * smoothstep(u[1].x, u[1].x + 0.22, max(c.r,max(c.g,c.b))),1);
}
fragment float4 blur(float4 p [[position]], Image src [[texture(0)]],
                     constant float4 *u [[buffer(0)]], constant float2 &axis [[buffer(1)]]) {
    float2 uv = p.xy/u[0].xy;
    float2 delta = axis * max(1.0,u[0].y/240.0) / u[0].xy;
    float3 sum = readScene(src,uv) * 0.2;
    for (int i=1;i<=4;i++) {
        sum += (readScene(src,uv+delta*i) + readScene(src,uv-delta*i)) * (5-i)*0.04;
    }
    return float4(sum,1);
}

bool blocked(float2 p, float2 dir, float4 box) {
    float2 lo = min(box.xy,box.zw), hi = max(box.xy,box.zw);
    if (all(p >= lo) && all(p <= hi)) return false;
    float2 inv = 1.0 / select(dir,float2(0.0001),abs(dir)<0.0001);
    float2 a = (lo-p)*inv, b = (hi-p)*inv;
    float2 nearT = min(a,b), farT = max(a,b);
    return max(0.001,max(nearT.x,nearT.y)) < min(0.999,min(farT.x,farT.y));
}

float3 customShader(float3 color, float2 uv, float time, Image scene);
fragment float4 composite(float4 pixel [[position]], Image scene [[texture(0)]],
                          Image glow [[texture(1)]], constant float4 *u [[buffer(0)]]) {
    float2 size = u[0].xy, uv = pixel.xy/size, st = uv;
    float t = u[0].z;
    float depth = uv.y - u[1].z;
    if (depth > 0) {
        float wave = sin(uv.y*180 + t*3 + sin(uv.x*21)) + 0.5*sin(uv.y*315-t*4);
        st += float2(0.009*wave,0.005*wave);
    }
    float shade = 0, heat = 0;
    int lights = int(u[3].x), boxes = int(u[3].y);
    for (int i=0;i<lights;i++) {
        float4 light = u[4+i];
        float2 d = light.xy - pixel.xy;
        float r = length(d)/light.z;
        if (r >= 1) continue;

        if (u[1].w > 0) {
            for (int j=0;j<boxes;j++) {
                float4 box = u[4+lights+j];
                if (all(light.xy>=box.xy) && all(light.xy<=box.zw)) continue;
                if (blocked(pixel.xy,d,box)) {
                    shade = max(shade,(1-r)*light.w);
                    break;
                }
            }
        }
    }
    for (int i=0;i<int(u[3].z);i++) {
        float4 emitter = u[4+lights+boxes+i];
        float2 delta = (pixel.xy-emitter.xy)/max(abs(emitter.zw),float2(1));
        heat += saturate(1-length((delta+float2(0,0.55))*float2(1.3,0.95)));
    }
    st.x += u[1].y * saturate(heat) * 0.012 * sin(t*6 + uv.y*125 + sin(t*3 + uv.x*47));
    float3 c = readScene(scene,st) * (1-saturate(shade*u[1].w));
    c += readScene(glow,st) * u[0].w * (1-saturate(c));
    float fog = smoothstep(0.32,0.87,uv.y + 0.06*sin(uv.x*12+t*0.5));
    c = mix(c,float3(0.43,0.55,0.78),fog*u[2].x);
    float ray = uv.x + uv.y*0.32 + t*0.009;
    c += u[2].y * float3(0.6,0.8,1) * pow(saturate(0.5+0.3*sin(ray*45)+0.2*sin(ray*111)),3.0) * (1-uv.y);
    float2 cell = uv * float2(12,7) + float2(0.1*sin(t),t*0.32);
    float seed = fract(sin(dot(floor(cell),float2(33.1,74.9)))*4567.0);
    float spark = 1-smoothstep(0.0,0.045,length(fract(cell)-0.25-seed*0.5));
    c += float3(1,0.54,0.18)*u[2].z*spark*smoothstep(0.65,1.0,seed)*(0.6+0.4*sin(t*3+seed*60));
    if (depth > 0) {
        float3 mirror = readScene(scene,float2(st.x,2*u[1].z-st.y));
        c = mix(c,mirror,0.36)*float3(0.47,0.77,0.96)+float3(0.01,0.06,0.11);
        c += float3(0.16,0.37,0.48)*(1-smoothstep(0.0,1.5/size.y,depth));
    }
    return float4(customShader(c,uv,t,scene),1);
}
)
