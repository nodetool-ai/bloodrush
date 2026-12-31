uniform vec3 eye;
uniform vec4 lens; // camera yaw, pitch down, bank, focal length
uniform vec4 rider; // heading, waterline, height above it, landing
uniform vec3 pose; // pitch, roll, rail pressure
uniform float aspect,time,pixels;
uniform sampler2D grain,tide;
uniform vec2 origin,cell;
uniform vec4 bands[16]; // wave vector, phase at board, amplitude
uniform vec4 isles[9]; // local centre, radius, rotation
const vec3 sun=vec3(.346,.182,.9203);
const vec3 haze=vec3(.79,.875,.885);
const float pi=3.14159265359;
mat2 rot(float a){return mat2(cos(a),sin(a),-sin(a),cos(a));}
vec4 project(vec3 p) {
    vec3 v=p-eye;
    v.xz=rot(lens.x)*v.xz;
    v.yz=rot(-lens.y)*v.yz;
    v.xy=rot(lens.z)*v.xy;
    return vec4(v.x*lens.w/aspect,v.y*lens.w,1.00018*v.z-.14,v.z);
}
vec3 skyRay(vec2 screen) {
    vec3 v=vec3(rot(-lens.z)*(screen*vec2(aspect,1.)),lens.w);
    v.yz=rot(lens.y)*v.yz;
    v.xz=rot(-lens.x)*v.xz;
    return normalize(v);
}
vec3 horizon(vec3 v) {
    return mix(haze,vec3(1.,.876,.698),pow(max(0.,dot(v,sun)),8.));
}
vec3 mist(vec3 color,vec3 p) {
    float dist=length(p-eye);
    vec3 fog=horizon(normalize(p-eye));
    return mix(color,fog,smoothstep(.0,510.,dist+60.)*.96+.04);
}
vec2 pool(vec2 p) {
    vec2 uv=(p/.14+cell+.5)/vec2(144.,96.);
    vec2 mask=smoothstep(vec2(.0),vec2(.17),.5-abs(uv-.5));
    return textureLod(tide,uv,0.).rg*mask.x*mask.y;
}
float shore(vec2 p) {
    float d=100.;
    for(int i=0;i<9;i++){
        vec4 a=isles[i];
        vec2 delta=p-a.xy;
        float len=length(delta);
        if(len>a.z*1.3+90. || a.z==0.)continue;
        float t=atan(delta.y,delta.x);
        float r=a.z*(1.+.14*sin(3.*t+a.w)+.085*cos(5.*t-a.w)+.042*sin(9.*t+2.*a.w));
        d=min(d,len-r);
    }
    return d;
}
// y, two slope components and a dimensionless measure of crest compression.
// Band-limit shorter components as the ocean grid opens up in the distance.
vec4 swell(vec2 p,float beach,out vec2 flow) {
    flow=vec2(.29,.12);
    vec4 result=vec4(0.);
    float dist=length(p);
    for(int i=0;i<16;i++){
        vec4 b=bands[i];
        float k=length(b.xy);
        float phase=dot(b.xy,p)+b.z;
        float c=cos(phase),s=sin(phase),c2=2.*c*c-1.;
        float height=c+.19*c2+.14*c*s;
        float deriv=-s*(1.+.76*c)+.14*c2;
        float crest=k*(c+.61*c2+.37*s);
        float amp=b.w*(1.-smoothstep(27.,81.,dist*k));
        flow+=b.xy*(amp*c*sqrt(9.81/k));
        result+=amp*vec4(height,b.xy*deriv,crest);
    }
    float shoal=1.-smoothstep(15.,42.,beach);
    float scale=mix(.19,1.,smoothstep(-1.,15.,beach))*(1.+.23*shoal);
    result.xyz*=scale;
    result.w+=.10*shoal+.23*(1.-smoothstep(1.,8.,beach));
    return result;
}
vec4 swell(vec2 p,float beach) {
    vec2 unused;
    return swell(p,beach,unused);
}
