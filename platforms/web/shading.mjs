// Vertex layout for render3d.IndexedMesh. Callers supply any cutaway
// predicate and per-part deformation in GLSL. Unskinned batches use
// world-space metres, the palette carries world-space translations.
export function indexedVertex({slots=1,units=1,uniforms='',hidden='false',deform=''}={}) {
  if(!Number.isInteger(slots)||slots<1||!Number.isFinite(units)||units<=0)throw RangeError('Invalid palette');
  return `#version 300 es
precision highp float;
precision highp int;
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 coord;
layout(location=3) in vec4 info;
uniform mat4 vp;
uniform highp sampler2D bones;
uniform int first;
${uniforms}
uniform int parts;
out vec3 world;
out vec3 face;
out vec3 local;
out vec2 uv;
out vec4 pigment;
flat out int finish;
flat out int instance;
flat out int section;
vec3 unpackRGB(float c) {
    uint a=uint(c);
    return vec3((a>>16u)&255u,(a>>8u)&255u,a&255u)/255.;
}
void main() {
    instance = first+gl_InstanceID;
    int part=int(info.z);
    section=part;
    if (parts==1) {
        int j=part+${slots}*instance;
        if(${hidden}) {
            gl_Position=vec4(0.,0.,2.,1.); return;
        }
        vec4 a=texelFetch(bones,ivec2(0,j),0);
        vec4 b=texelFetch(bones,ivec2(1,j),0);
        vec4 c=texelFetch(bones,ivec2(2,j),0);
        vec4 d=texelFetch(bones,ivec2(3,j),0);
        mat3 basis=mat3(a.xyz,b.xyz,c.xyz);
        world=d.xyz+basis*position*float(${units});
        face=normalize(mat3(cross(b.xyz,c.xyz),cross(c.xyz,a.xyz),cross(a.xyz,b.xyz))*normal);
        ${deform}
    } else {
        world=position;
        face=normal;
    }
    local=position;
    uv=coord;
    pigment=vec4(unpackRGB(info.x),info.w);
    finish=int(info.y);
    gl_Position=vp*vec4(world,1.);
}
`;

}

// Tyre palettes store contact normal and squash in the affine padding.
export function tyrePatch({first, stride, radius}) {
  return `if(part>=${first} && (part-${first})%${stride}==0 && d.w>.00001) {
            vec3 up=vec3(a.w,b.w,c.w);
            float h=dot(world-d.xyz,up)+float(${radius})-d.w;
            // Blend into a flattened patch with a soft transition at its edges.
            float f=1.-smoothstep(-.001,.0025,h);
            world+=up*max(0.,.00058-h)*f;
            face=normalize(mix(face,-up,f*.75));
        }`;
}

export const depth = `#version 300 es
precision highp float;
void main() {}
`;

export const screen = `#version 300 es
precision highp float;
out vec2 uv;
void main(){
    uv=vec2((gl_VertexID<<1)&2,gl_VertexID&2);
    gl_Position=vec4(uv*2.-1.,1.,1.);
}
`;

// Reusable fragments. Include "lightMath" before the dependent chunks.
export const lightMath = `
const float PI=3.14159265;
vec3 linearize(vec3 s) { return s*s; }
float sat(float x){ return clamp(x,0.,1.); }
float hash(vec2 p){ return fract(52.982*fract(dot(p,vec2(.06711056,.00583715)))); }
float sq(float x){ return x*x; }
float p5(float x){ float q=x*x;return q*q*x; }
float smoothBox(vec2 p,vec2 size,float feather) {
    vec2 d=abs(p)-size;
    return 1.-smoothstep(-feather,feather,max(d.x,d.y));
}
// ACES fit. Keep lighting linear up to the final display transform.
vec3 film(vec3 x){
    x=max(x,vec3(0));
    vec3 y=(x*(2.51*x+.03))/(x*(2.43*x+.59)+.14);
    return sqrt(clamp(y,0.,1.));
}
`;
export const shadowPCF = `
float shadowPCF(vec3 p,float cosine,bool localOnly,
        sampler2DShadow depthMap,mat4 shadowVP,sampler2DShadow parkMap,mat4 parkVP) {
    vec3 st=(shadowVP*vec4(p,1.)).xyz*.5+.5;
    float edge=max(abs(st.x-.5),abs(st.y-.5));
    float l=1.;
    if(edge<.5 && st.z<1.){
        float bias=(.00023+.00057*(1.-sat(cosine)))*(localOnly?.62:1.);
        st.z-=bias;
        vec2 s=1./vec2(textureSize(depthMap,0));
        s*=localOnly?1.86:.88;
        l=texture(depthMap,st)*.24;
        l+=texture(depthMap,st+vec3(s*vec2(.91,.42),0))*.19;
        l+=texture(depthMap,st+vec3(s*vec2(-.42,.91),0))*.19;
        l+=texture(depthMap,st+vec3(s*vec2(-.91,-.42),0))*.19;
        l+=texture(depthMap,st+vec3(s*vec2(.42,-.91),0))*.19;
    }
    if(!localOnly){
        vec3 st2=(parkVP*vec4(p,1.)).xyz*.5+.5;
        st2.z-=.00073+.0012*(1.-sat(cosine));
        if(max(abs(st2.x-.5),abs(st2.y-.5))<.5)
            l=min(mix(l,1.,smoothstep(.42,.495,edge)),texture(parkMap,st2));
    }
    return l;
}
`;
export const studioLight = `
// Softbox and roof strip reflections evaluated in direction space.
vec3 room(vec3 r,float rough){
    vec3 color=mix(vec3(.085,.073,.06),vec3(.29,.375,.47),sat(.42+.68*r.y));
    float blur=.014+.72*rough*rough;
    vec2 roof=r.xz/max(.01,r.y);
    float lamp=smoothBox(roof-vec2(.56,-.44),vec2(.11,1.58),blur);
    lamp+=smoothBox(roof-vec2(-.68,.7),vec2(.87,.175),blur);
    lamp+=smoothBox(roof-vec2(-.68,1.17),vec2(.87,.08),blur);
    color+=lamp*vec3(5.3,5.4,5.7);
    vec2 wall=r.xy/max(.01,-r.z);
    color+=vec3(.56,.82,1.)*6.*smoothBox(wall-vec2(.52,.36),vec2(1.37,.132),blur);
    vec2 side=r.zy/max(.01,-r.x);
    color+=vec3(1.,.51,.24)*4.*smoothBox(side-vec2(-.4,.31),vec2(1.2,.075),blur);
    color+=vec3(2.6,2.1,1.8)*smoothBox(r.zy/max(.01,r.x)-vec2(.48,.37),vec2(.88,.16),blur);
    return mix(color,vec3(.32,.33,.36),sat(rough*rough*1.41));
}
`;
export const material = `
vec3 specular(vec3 n,vec3 v,vec3 l,vec3 f0,float roughness) {
    vec3 h=normalize(v+l);
    float nh=sat(dot(n,h)), nv=max(.0001,dot(n,v)), nl=max(.0001,dot(n,l));
    float a=roughness*roughness;
    float a2=a*a;
    float distribution=a2/max(1e-6,PI*sq(nh*nh*(a2-1.)+1.));
    float g=.5/(nl*mix(nv,1.,a)+nv*mix(nl,1.,a));
    vec3 f=mix(f0,vec3(1.),p5(1.-sat(dot(v,h))));
    return f*distribution*g;
}
vec3 shadeMetal(vec3 base,vec3 n,vec3 v,vec3 sun,float metallic,float roughness,
        float coat,float ao,float visibility,vec3 ambient,vec3 key,vec3 env,out vec3 diffuse,out vec3 f0) {
    f0=mix(vec3(.041),base,metallic);
    float nv=sat(dot(n,v)), nl=sat(dot(n,sun));
    vec3 fresnel=mix(f0,max(f0,vec3(1.-roughness)),p5(1.-nv));
    diffuse=base*(1.-metallic)*(1.-fresnel);
    vec3 c=ambient*diffuse*ao;
    c+=key*nl*visibility*(diffuse/PI+specular(n,v,sun,f0,roughness));
    c+=env*fresnel*mix(.92,.26,roughness)*ao;
    if(coat>0.){
        c+=coat*env*(.038+.36*p5(1.-nv));
        c+=coat*visibility*nl*specular(n,v,sun,vec3(.039),.21);
    }
    return c;
}
`;

export const post = `#version 300 es
precision highp float;
uniform sampler2D scene;
uniform sampler2D sceneZ;
uniform vec2 clipping;
uniform float focus;
uniform float aperture;
uniform vec2 bounds;
uniform int quality;
in vec2 uv;
out vec4 outColor;
float depth(vec2 p){
    float z=texture(sceneZ,p).r;
    return clipping.x*clipping.y/(clipping.y-z*(clipping.y-clipping.x));
}
float lum(vec3 c){return dot(c,vec3(.299,.587,.114));}
vec3 antialias(vec3 c,vec2 px) {
    vec3 n=texture(scene,uv+vec2(0.,px.y)).rgb;
    vec3 s=texture(scene,uv-vec2(0.,px.y)).rgb;
    vec3 e=texture(scene,uv+vec2(px.x,0.)).rgb;
    vec3 w=texture(scene,uv-vec2(px.x,0.)).rgb;
    float l=lum(c), l1=lum(n),l2=lum(s),l3=lum(e),l4=lum(w);
    float mn=min(l,min(min(l1,l2),min(l3,l4)));
    float mx=max(l,max(max(l1,l2),max(l3,l4)));
    if(mx-mn<max(.04,mx*.135))return c;
    vec2 dir=vec2(l2-l1,l3-l4);
    dir=clamp(dir/(min(abs(dir.x),abs(dir.y))+.032),-4.,4.)*px;
    vec3 pair=.5*(texture(scene,uv-dir*.29).rgb+texture(scene,uv+dir*.29).rgb);
    return mix(pair,.25*(n+s+e+w),.21);
}
void main() {
    vec2 px=1./bounds;
    float d=depth(uv);
    vec3 c=texture(scene,uv).rgb;
    c=antialias(c,px);
    float blur=min(4.5,max(0.,abs(d-focus)-focus*.176)*aperture/max(d,.09));
    if(quality>0 && blur>.32){
        vec3 acc=c*1.6;
        float weight=1.6;
        vec2 delta=vec2(1.,0.);
        for(int i=1;i<=9;i++){
            vec2 q=uv+delta*sqrt(float(i)/9.)*blur*px;
            float w=smoothstep(-focus*.19,.01,depth(q)-d);
            acc+=texture(scene,q).rgb*w;
            weight+=w;
            delta=mat2(-.737,.675,-.675,-.737)*delta;
        }
        c=mix(c,acc/weight,smoothstep(.32,1.3,blur));
    }
    // Opposite sample pairs cancel the slope of a flat surface.
    float ao=0.;
    if(quality>0 && d<8.){
        float radius=min(.052,.031*d);
        float theta=6.28*fract(52.982*fract(dot(gl_FragCoord.xy,vec2(.06711,.005837))));
        vec2 delta=vec2(cos(theta),sin(theta));
        for(int i=0;i<6;i++) {
            vec2 off=delta*(.18+.16*float(i))*radius*min(1.3/d,6.)*vec2(bounds.y/bounds.x,1.);
            vec2 dz=(d-vec2(depth(uv+off),depth(uv-off)))/radius;
            vec2 test=clamp(dz*3.-.107,-.55,1.)*(1.-smoothstep(vec2(.6),vec2(1.8),abs(dz)));
            ao+=max(0.,test.x+test.y);
            delta=mat2(.366,.931,-.931,.366)*delta;
        }
        c*=1.-min(.47,ao*.059)*(1.-smoothstep(4.5,8.,d));
    }
    vec2 edge=uv*2.-1.;
    c*=1.025-.086*dot(edge,edge);
    c+=.0055*(fract(52.982*fract(dot(gl_FragCoord.xy,vec2(.06711056,.00583715))))-.5);
    outColor=vec4(clamp(c,0.,1.),1.);
}
`;
