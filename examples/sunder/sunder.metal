// One ordered batch of painted sprites, type, distance fields and emissive
// effects. RGB is premultiplied. Additive light contributes zero coverage.
struct Sprite {
    float4 rect;       // center, extent in arena coordinates
    float4 material;   // angle, kind, additive, parameter
    float4 tint;
    float4 camera;     // translation, scale, roll
};
struct SpriteOut {
    float4 position [[position]];
    float2 local;
    float4 color;
    float3 mat [[flat]];
    float2 size [[flat]];
};
float2 spin(float2 p, float a) {
    return float2(p.x*cos(a)-p.y*sin(a),p.y*cos(a)+p.x*sin(a));
}
vertex SpriteOut spriteVertex(uint v [[vertex_id]], uint i [[instance_id]],
                              device const Sprite *sprites [[buffer(0)]]) {
    const float2 corners[] = {{-1,-1},{1,-1},{-1,1},{1,-1},{1,1},{-1,1}};
    Sprite s = sprites[i];
    float2 local = corners[v];
    float2 p = s.rect.xy + spin(local * s.rect.zw * .5, s.material.x);
    float2 ndc = (spin(p - float2(800,450),s.camera.w)*s.camera.z + s.camera.xy)/float2(800,-450);
    return {float4(ndc,0,1),local,s.tint,s.material.yzw,abs(s.rect.zw)};
}

float hash21(float2 p) {
    float3 p3 = fract(float3(p.xyx)*float3(.1031,.1030,.0973));
    p3 += dot(p3, p3.yzx+33.33);
    return fract((p3.x+p3.y)*p3.z);
}
float noise2(float2 p) {
    float2 id = floor(p), f = fract(p);
    f = f*f*(3-2*f);
    return mix(mix(hash21(id),hash21(id+float2(1,0)),f.x),
               mix(hash21(id+float2(0,1)),hash21(id+1),f.x),f.y);
}
float fillAA(float d, float aa) { return 1-smoothstep(-aa,aa,d); }
float band(float r, float rad, float w, float aa) { return fillAA(abs(r-rad)-w,aa); }
constexpr sampler atlas(filter::linear, mip_filter::linear, address::clamp_to_edge);

float3 sky(Image img, float2 uv, float time, float phase, float focus, float title) {
    float2 p = (uv-float2(.50+.122*title,.345))*float2(1.7778,1);
    float r = length(p);
    float a = atan2(p.y,p.x);
    float2 st = uv;
    float w = (1-smoothstep(.2,.5,abs(uv.x-.5))) * (1-smoothstep(.3,.8,uv.y));
    st.x += .018*w*sin(time*.27+uv.y*8);
    st.y += .005*w*sin(uv.x*15+time*.4);
    float3 col = img.sample(atlas,st).rgb;
    float dawn = saturate(-phase);
    float lum = dot(col,float3(.26,.64,.10));
    float3 blue = mix(float3(.018,.035,.16),float3(.35,.76,.98),lum*lum);
    blue += pow(lum,6.0)*float3(.45,.32,.27);
    float3 fire = mix(float3(.065,.028,.12),float3(.98,.19,.09),lum*lum);
    fire += pow(lum,6.0)*float3(.21,.56,.18);
    col = mix(mix(col,blue,saturate(phase)),fire,saturate(phase-1));
    float3 sun = mix(float3(1,.70,.38),float3(.48,.88,1),saturate(1-abs(phase-1)));
    float radius = .131 + title*.048;
    float d = r - radius;
    float rays = .6+.35*noise2(float2(a*80,time*.6))+.28*sin(a*13-time*.13);
    col += sun*(.10*rays*exp(-abs(d)*4)+.48*exp(-abs(d)*25));
    float clouds = noise2(st*float2(4,22)-float2(time*.08,0))*.6+noise2(st*float2(14,72))*.4;
    float horizon = smoothstep(.38,.57,st.y+clouds*.083);
    float3 disk = mix(float3(.055,.058,.116),float3(.33,.145,.164),r/radius*.42+clouds*.16);
    disk += sun*pow(saturate(r/radius),9.0)*.24;
    col = mix(col,mix(disk,float3(1,.96,.78),dawn),fillAA(d,.0009)*(1-horizon));
    col += (sun+.25)*(band(d,0,.0016,.0007)+.4*band(d,.016,.0005,.00055)
        + .2*band(d,.023,.0005,.0006)+.85*exp(-abs(d)*180)*rays)*(1-horizon);
    col += (sun+.15)*pow(saturate(1-abs(d)*16),4.0)*pow(saturate(-p.y*5.2),5.0);
    float shaft = uv.x + uv.y*.42 + time*.012;
    float ray = pow(saturate(.51+.28*sin(shaft*48)+.22*sin(shaft*129)),4.0);
    col += sun*ray*.08*(1-uv.y);
    col *= 1-.46*smoothstep(.35,.78,length(uv-.5));
    col *= 1-.27*smoothstep(.52,.96,uv.y);
    col = mix(col,col*float3(.34,.54,.70),focus);
    return col;
}

fragment float4 spriteFragment(SpriteOut v [[stage_in]], constant float4 *u [[buffer(0)]],
    Image bg [[texture(0)]], Image head [[texture(1)]], Image scale [[texture(2)]],
    Image blade [[texture(3)]], Image type [[texture(4)]]) {
    float2 p = v.local, uv = p*.5+.5;
    float r = length(p), aa = max(.0001,fwidth(r)*.7);
    int kind = int(v.mat.x);
    float t = u[0].z, f = v.mat.z;
    float4 c = float4(1);
    if (kind == 0) return float4(sky(bg,uv,t,u[2].w,u[3].w,f)*v.color.rgb,1);
    if (kind < 4) {
        if (kind == 1) c = head.sample(atlas,uv);
        if (kind == 2) c = scale.sample(atlas,uv);
        if (kind == 3) c = blade.sample(atlas,uv);
        if (f < 0) {
            float l = dot(c.rgb,float3(.26,.65,.09));
            c.rgb = float3(.46+smoothstep(.49,.54,l)*15)*c.a;
        } else c.rgb += f*c.a;
    } else if (kind == 4) {
        float2 at = float2(fmod(f,16.0),floor(f/16.0));
        c = type.sample(atlas,(at+uv)/float2(16,12));
    } else if (kind == 6) {
        c *= fillAA(r-.96,aa);
    } else if (kind == 7) {
        c *= pow(saturate(1-r),3.0);
    } else if (kind == 8) {
        c *= band(r,1-f-.01,f,aa);
    } else if (kind == 9) {
        float2 q = sqrt(abs(p));
        c *= fillAA(q.x+q.y-1,aa*1.35);
    } else if (kind == 10) {
        c *= fillAA(abs(p.x)+abs(p.y)-.98,aa);
    } else if (kind == 11) {
        c *= fillAA(abs(p.y)-(1-uv.x),aa);
    } else if (kind == 12) {
        // Hot core with a dark rim remains visible on both sky and armor.
        float d = length(float2(p.x*1.15,p.y));
        c.rgb = mix(float3(.22,.012,.07),float3(1,.09,.015),fillAA(d-.76,aa));
        c.rgb += float3(1,.89,.52)*fillAA(d-.46,aa);
        c *= fillAA(d-.95,aa);
    } else if (kind == 13) {
        float a = atan2(p.y,p.x);
        float2 q = spin(p,t*1.35);
        float diamond = abs(q.x)+abs(q.y);
        float marks = pow(abs(cos(a*6+t)),42.0);
        float b = band(r,.65,.021,aa)+band(r,.80,.009,aa)+marks*band(r,.80,.069,aa);
        b += band(diamond,.77,.019,aa);
        float disk = fillAA(r-.66,aa);
        float3 hot = float3(1,.12,.02);
        float3 lit = float3(1,.76,.34);
        if (f < 0) { hot=float3(.01,.85,.86); lit=float3(.65,1,1); }
        float3 ink = float3(.075,.012,.058)+hot*.35;
        ink = mix(ink,hot,smoothstep(.16,.59,r));
        ink += lit*band(r,.52,.014,aa);
        ink += hot*.57*(1-smoothstep(.17,.48,r));
        float gem = abs(p.x)*1.58+abs(p.y);
        ink = mix(ink,float3(1,.985,.79),fillAA(gem-.41,aa));
        if (abs(f)>1.5) ink *= 1-.89*fillAA(gem-.20,aa);
        c = float4(ink*disk+lit*b,saturate(disk+b));
    } else if (kind == 14) {
        c *= pow(1-uv.y,f);
    } else if (kind == 15) {
        float x = uv.x*v.size.x*.012;
        float fire = noise2(float2(x*1.3-t*16,p.y*11+t))+.48*noise2(float2(x*5-t*33,p.y*33));
        float d = abs(p.y + .055*sin(x*3-t*36))-.16*fire;
        c *= saturate((1-abs(p.y))*fire*1.3)+fillAA(d-.31,.05);
        c.rgb += float3(1,.86,.43)*fillAA(d-.13,.055);
    } else if (kind == 16) {
        float a = atan2(p.y,p.x);
        float s = hash21(float2(floor(a*185),floor(t*28)));
        c *= saturate(s*3-2)*smoothstep(.28+.4*s,1.3,r);
    } else if (kind == 17) {
        float n = noise2(float2(uv.x*9, f))-.5;
        n += .33*(noise2(float2(uv.x*43,f))-.5);
        n += .14*(noise2(float2(uv.x*120,f))-.5);
        float d = abs(p.y-n*(1-p.x*p.x));
        c *= (fillAA(d-.021,.024)+.4*exp(-d*12))*(1-p.x*p.x);
    } else if (kind == 18) {
        float a = fract(atan2(p.y,p.x)/6.283185+.25);
        c *= band(r,.95,.023,aa)*(a < f ? 1.0 : .18);
    } else if (kind == 19) {
        c *= smoothstep(.55,1.22,r);
    }
    c *= v.color.a;
    return float4(c.rgb*v.color.rgb,c.a*(1-v.mat.y));
}

float3 customShader(float3 c, float2 uv, float t, Image scene) {
    float2 p = uv-.5;
    float2 fringe = .004*p*dot(p,p);
    c.r += .32*(readScene(scene,uv+fringe).r-readScene(scene,uv).r);
    c.b += .32*(readScene(scene,uv-fringe).b-readScene(scene,uv).b);
    c = saturate((c-.39)*1.065+.39);
    float grain = hash21(floor(uv*float2(1600,900))+floor(t*24));
    return c + .024*(grain-.5);
}
