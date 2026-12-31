import {indexedVertex, tyrePatch, lightMath, shadowPCF, studioLight, material} from '../../platforms/web/shading.mjs';
import {PARTS} from './blood.mjs';

export const model=indexedVertex({
  slots:PARTS, units:.001,
  uniforms:'uniform int hideShell; uniform int hideWheel;',
  hidden:'(part==1 && hideShell==instance+1) || hideWheel==j+1',
  deform:tyrePatch({first:9,stride:12,radius:.055}),
});

const common = `
precision highp float;
precision highp int;
precision highp sampler2DShadow;
precision highp sampler2DArray;
uniform vec3 eye;
uniform vec3 sun;
uniform int studio;
uniform int circuit;
uniform sampler2DShadow depthMap;
uniform sampler2DShadow parkMap;
uniform mat4 shadowVP;
uniform mat4 parkVP;
uniform sampler2D noiseMap;
uniform vec3 hub[4];
uniform vec4 cars[5];
uniform vec3 origin;
uniform float time;
uniform vec3 team[6];
uniform float brake[6];
uniform vec4 bounds;
${lightMath}
${shadowPCF}
vec4 cells(vec2 p){ return texture(noiseMap,(p+.5)/256.); }
float noise(vec2 p){ vec2 q=floor(p), f=fract(p);return cells(q+f*f*(3.-2.*f)).r; }
float shadow(vec3 p,float cosine){
    return shadowPCF(p,cosine,studio==1,depthMap,shadowVP,parkMap,parkVP);
}
float contact(vec3 p) {
    float a=1.;
    if(studio==0) {
        for(int i=1;i<5;i++){
            vec3 diff=cars[i].xyz-p;
            vec2 proj=diff.xz-sun.xz*diff.y/sun.y;
            float dist=dot(proj,proj);
            float far=smoothstep(1.34,1.98,distance(origin,cars[i].xyz));
            a*=1.-cars[i].w*(.4+.49*far)*exp(-45.*dist);
        }
    }
    if(dot(p-origin,p-origin)>.29)return a;
    for(int i=0;i<4;i++) {
        vec3 d=hub[i]-p;
        a*=1.-.85*exp(-444.*dot(d.xz,d.xz)-max(0.,d.y-.055)*31.);
    }
    vec3 d=origin-p;
    float blade=dot(d.xz,d.xz);
    return a*(1.-.71*exp(-48.*blade-14.*max(0.,d.y-.08)));
}
${studioLight}
vec3 sky(vec3 r) {
    float h=max(.0,r.y);
    float vl=sat(dot(r,sun));
    vec3 horizon=circuit==2?vec3(1.48,1.,.72):vec3(1.11,1.19,1.27);
    vec3 blue=circuit==1?vec3(.04,.31,.74):vec3(.042,.217,.54);
    vec3 col=mix(blue,horizon,exp(-9.8*h));
    col+=vec3(1.,.75,.41)*(.19*pow(vl,7.)+2.85*pow(vl,325.)+18.*pow(vl,3400.));
    return col;
}
vec3 haze(vec3 col,vec3 p,float density) {
    vec3 ray=p-eye;
    vec3 air=circuit==2?vec3(1.,.69,.49):vec3(.88,.91,1.);
    float d=max(0.,length(ray)-2.);
    return mix(col,air,1.-exp(-d*density*exp(-.094*max(0.,p.y))));
}
`;

const livery = `
uniform sampler2DArray prints;
uniform sampler2D art;
uniform int phantom;
vec3 raceArt(vec2 st) {
    if(instance==0 || phantom==1)return texture(art,st).rgb;
    float halfId=step(.5,st.y);
    return texture(prints,vec3(st.x,st.y*2.-halfId,16.+float(instance-1)*3.+halfId)).rgb;
}
float printIndex(){
    return finish==33 && instance>0 && phantom==0 ? 15.+float(instance-1)*3. : float(finish-32);
}
`;

export const surface = `#version 300 es
`+common+`
in vec3 world;
in vec3 face;
in vec3 local;
in vec2 uv;
in vec4 pigment;
flat in int finish;
flat in int instance;
flat in int section;
uniform int parts;
`+livery+`
uniform float countdown;
uniform float fading[6];
out vec4 outColor;
vec3 sticker(vec3 rgb) {
    float spot=clamp(rgb.r-max(rgb.g,rgb.b),0.,1.);
    return rgb+spot*(team[instance]-vec3(1.,0.,0.));
}
// A mixed surface of hard-pack, wheel ruts and loose aggregate. UV.x
// measures lane offset in half-widths and UV.y is arc length in metres.
void terrain(inout vec3 c, inout vec3 n, inout float ao, inout float rough) {
    bool road=finish==16;
    float turn=road?ao:0.;
    vec2 p=world.xz+world.y*vec2(.397,.516);
    vec4 chunk=cells(p*11.7), chip=cells(p*96.7), fine=cells(p*431.);
    float big=noise(p*1.6);
    float grain=(chip.r-.5)*.331+(fine.g-.5)*.326;
    float loose=1.;
    float groove=0.;
    float marks=0.;
    ao=1.;
    if(road){
        float s=uv.y, x=uv.x;
        float bend=clamp(1.7*turn,-.27,.27);
        float t=x-bend-.082*sin(.84*s)-.061*sin(1.33*s+.31)-.036*(big-.5);
        loose=smoothstep(.33,.96,abs(x)+.09*(chunk.b-.5));
        float ripple=cells(vec2(t*86.,s*1.34)).b;
        float lines=cells(vec2(t*173.+(chunk.g-.5)*.9,s*1.27)).g;
        float wash=cells(vec2(t*15.,s*.7)).g;
        float pos=abs(t+.048*sin(s*.81));
        groove=exp(-5.*pos*pos);
        float dark=exp(-1160.*sq(pos-.07))+.81*exp(-1540.*sq(pos-.19));
        float wear=mix(ripple,lines,.49)-.5;
        marks=(.73+.39*wash)*groove*(.097*dark+.095+.15*wear);
        c*=.93+(.5-loose)*.034+.253*wear+.32*(wash-.5);
        c=mix(c,c*vec3(.764,.812,.84),loose*.64);
        c-=marks*vec3(.815,.63,.53);
        c+=vec3(.049,.03,.018)*(grain+.52)*(1.-loose);
        // Alternating paint on the ridged inside kerb.
        float border=smoothstep(.802,.83,abs(x)+.006*grain);
        if(turn*x>.164 && border>0.){
            float band=step(.49,fract(s*1.25));
            vec3 paint=mix(vec3(.873,.812,.707),vec3(.836,.185,.064),band);
            c=mix(c,paint,border*min(1.,.844+grain*.51));
        }
        float edge=smoothstep(.865,1.,abs(x));
        ao*=1.-edge*.59;
        if(s<.36) {
            float check=mod(floor(x*11.)+floor(s/.178),2.);
            c=mix(c,mix(vec3(.133,.118,.098),vec3(.942,.901,.813),check),.82+grain*.33);
        }
        ao*=contact(world);
    }
    float pebbles=smoothstep(.694,.93,chip.b)*(.195+loose*.37);
    c*=1.+(big-.5)*.16+(chunk.a-.5)*(.17+.14*loose)+grain*.74;
    c+=vec3(.63,.61,.53)*pebbles*chip.r;
    c*=1.-smoothstep(.75,.95,chip.a)*.39;
    vec2 b=(chip.rg-.5)*(.33+.36*loose)+(fine.rg-.5)*.395+(chunk.gb-.5)*.124;
    n=normalize(n+vec3(b.x,0.,b.y));
    rough=.882-.196*groove;
}
${material}
vec3 illuminate(vec3 base,vec3 n,vec3 v,float metallic,float roughness,float coat,float ao,float visibility){
    bool shop=studio==1;
    vec3 reflection=reflect(-v,n);
    vec3 ambient=shop?mix(vec3(.099,.087,.08),vec3(.39,.46,.56),n.y*.5+.5):
        mix(vec3(.32,.204,.128),vec3(.48,.62,.75),n.y*.5+.5);
    vec3 key=shop?vec3(3.35,3.15,2.95):vec3(4.,3.41,2.88);
    if(!shop && circuit==2) key=vec3(4.21,2.88,1.96);
    vec3 env=shop?room(reflection,roughness):
        mix(vec3(.29,.194,.126),sky(reflection),smoothstep(-.25,.25,reflection.y));
    vec3 diffuse,f0;
    vec3 c=shadeMetal(base,n,v,sun,metallic,roughness,coat,ao,visibility,ambient,key,env,diffuse,f0);
    if(shop) {
        vec3 l=normalize(vec3(-.84,.47,-.73));
        vec3 rim=vec3(2.94,3.83,5.25);
        float edge=sat(dot(n,l));
        c+=edge*rim*(diffuse*.26+specular(n,v,l,f0,max(.31,roughness)))*ao;
        vec3 kicker=normalize(vec3(.46,.13,-.96));
        c+=sat(dot(n,kicker))*vec3(1.42,.39,.11)*diffuse*ao*.35;
    }
    return c;
}
void main() {
    if(parts==1 && fading[instance]>0. && hash(gl_FragCoord.xy)<fading[instance]) discard;
    vec3 n=normalize(face);
    vec3 view=normalize(eye-world);
    if(dot(n,view)<0.)n=-n;
    float rough=.64,metallic=0.,coat=0.,ao=pigment.a;
    vec3 color=pigment.rgb;
    vec3 emission=vec3(0);
    vec2 scr=local.xz+local.yy*vec2(.52,.97);
    float micro=cells(scr*1.38).r-.5;
    if(finish==1) {
        metallic=.86; rough=.286+micro*.07;
    } else if(finish==2) {
        coat=1.;rough=.275;
    } else if(finish==3||finish==8) {
        if(finish==8)color=texture(prints,vec3(1.-uv.x,uv.y,14.)).rgb;
        float dust=studio==1?.022:.25;
        color=mix(color,vec3(.63,.442,.25),dust*(.32+cells(scr*.24).r));
        color*=1.+micro*.18;
        rough=.74+micro*.09;
    } else if(finish==4) {
        vec2 weave=vec2(scr.x+scr.y,scr.y-scr.x)*.66;
        float w=sin(weave.x*3.14)*sin(weave.y*3.14);
        float k=1.-smoothstep(.7,1.9,length(fwidth(weave)));
        color*=1.+k*w*.29;
        metallic=.19; rough=.38+k*w*.08;coat=.3;
    } else if(finish==5 || finish==9 || finish==10) {
        color=team[instance];
        if(finish==9) {
            vec2 p=vec2(.5-sign(local.x)*local.z/300.,clamp((21.-local.y)/46.,.0,.993)*.5);
            color=sticker(raceArt(p));
        }
        if(finish==10) {
            vec2 p=vec2(clamp(.5-local.z/304.,0.,1.),.75-local.x/300.);
            color=sticker(raceArt(p));
        }
        rough=.24;coat=.88;metallic=.11;
    } else if(finish==6) {
        metallic=.26;rough=.115;coat=1.4;
        color*=vec3(.54,.65,.79);
    } else if(finish==7 || finish==15) {
        emission=linearize(color)*(finish==15?.24+brake[instance]*4.8:3.6);
        coat=.82;rough=.21;
    } else if(finish==16 || finish==17){
        terrain(color,n,ao,rough);
    } else if(finish==18) {
        float t=uv.x;
        float stripe=step(.75,fract(t*.392));
        float f=min(1.,max(0.,1.1-fwidth(t)*34.));
        float corrugated=sin(345.*t)*f;
        color=mix(color,vec3(.989,.597,.077),stripe);
        color*=1.+.139*corrugated;
        rough=.62+.17*corrugated;
    } else if(finish==19) {
        vec2 st=(world.xz+world.y*vec2(.787,.741));
        float rock=noise(st*.79)+.5*noise(st*2.7)+.39*noise(st*6.9);
        float bands=sin(world.y*3.4+.11*world.z+rock*.69);
        color*=.701+.218*rock+.065*bands;
        if(circuit==1)color=mix(color,vec3(.91,.947,1.),smoothstep(8.,12.,world.y+rock*2.+n.y*6.3));
        n=normalize(n+(cells(st*6.2).xyz-.5)*.28);
        rough=.945;
    } else if(finish==20) {
        color=mix(color*.56,color*1.25,uv.y);
        ao=.43+.57*uv.y;
        rough=.846;
    } else if(finish==22) {
        color=countdown>0.?vec3(1.,.073,.04):vec3(.13,1.,.39);
        emission=color*2.;
    } else if(finish>=32) {
        color=texture(prints,vec3(clamp(uv,.001,.999),printIndex())).rgb;
        if(finish==33) color=sticker(color);
        rough=parts==1?.385:.73;
        coat=parts==1?.27:0.;
    }
    if(parts==1) {
        if(section==0 || section==2 || section==3 || section==5) {
            ao*=.53+.47*smoothstep(-36.,35.,local.y);
        }
        if(section>=8 && (section-8)%12!=1)ao*=.76;
        if(section>=8 && (section-8)%12==1 && abs(local.x)<14. && length(local.yz)<35.)
            ao*=.69;
    }
    float visibility=shadow(world,dot(n,sun));
    vec3 base=linearize(color);
    vec3 result=illuminate(base,n,view,metallic,rough,coat,ao*(.71+.29*visibility),visibility)+emission;
    if(studio==0) result=haze(result,world,.0067);
    if(phantom==1)result=mix(result,vec3(.18,.93,1.),.69);
    outColor=vec4(film(result),1.);
}
`;

export const backdrop = `#version 300 es
`+common+`
in vec2 uv;
uniform mat3 rays;
uniform vec2 shift;
uniform sampler2D mirrorMap;
uniform float floorY;
uniform mat4 vp;
out vec4 outColor;
vec3 hangar(vec3 ray) {
    // Broad defocused door panels, strips and uprights of the pit shed.
    vec2 d=vec2(atan(ray.x,ray.z)*2.,ray.y);
    float v=.23+.14*sin(2.*d.x+.7)+.09*sin(8.*d.x);
    float door=1.-smoothstep(.72,1.08,abs(sin(d.x*1.14))+.11);
    vec3 col=vec3(.039,.057,.082)*v*door;
    float roof=smoothstep(.15,.43,ray.y);
    float wall=smoothstep(-.26,-.006,ray.y);
    col+=mix(vec3(.009,.011,.014),vec3(.022,.031,.048),roof);
    col*=.69+.31*wall;
    col+=door*vec3(.005,.009,.015)*(.5+.5*cos(ray.y*121.));
    float strip=exp(-sq((ray.y-.019)*38.))*(.36+.64*door);
    col+=strip*vec3(.109,.13,.159);
    col+=vec3(.155,.045,.009)*exp(-sq((ray.y+.034)*47.))*smoothstep(-.4,.4,cos(d.x*3.1));
    float lights=1.-smoothstep(.34,.75,abs(sin(d.x*1.8)));
    col+=lights*vec3(.75,.85,1.)*exp(-sq((ray.y-.158)*26.));
    return col;
}
vec3 bay(vec3 p,vec3 ray,float distance) {
    vec2 xz=p.xz;
    float fine=cells(xz*1547.).r;
    float scratches=cells(xz*vec2(515.,6179.)).g;
    float grain=(fine-.5)*.021+(scratches-.5)*.015;
    vec3 paint=vec3(.092,.099,.108)+grain;
    paint*=.86+.25*noise(xz*4.8)+.072*noise(xz*36.);
    float d=length(xz);
    float a=atan(p.x,p.z);
    float f=max(fwidth(d),.0001);
    float ring=1.-smoothstep(.002-f,.002+f,abs(d-.369));
    float outer=1.-smoothstep(.00087-f,.00087+f,abs(d-.386));
    float dash=smoothstep(.954,.988,cos(a*120.));
    float hashmarks=(1.-smoothstep(.005-f,.005+f,abs(d-.3935)))*dash;
    float seams=1.-smoothstep(.0012-f,.0012+f,abs(d-.414));
    float glow=1.-smoothstep(.0019-f,.0019+f,abs(d-.4115));
    paint=mix(paint,vec3(.009),seams*.86);
    paint=mix(paint,vec3(.47,.48,.51),.64*max(outer,hashmarks));
    paint=mix(paint,mix(vec3(.28,.29,.298),vec3(.93,.15,.014),smoothstep(.5,.53,cos(a*4.-.3))),ring*.86);
    float spot=exp(-2.8*d*d);
    vec3 st=(shadowVP*vec4(p,1.)).xyz*.5+.5;
    float shade=1.;
    if(max(abs(st.x-.5),abs(st.y-.5))<.493){
        // A broad overhead light softens the penumbra on the work surface.
        vec2 delta=vec2(.0023,.0018);
        shade=0.;
        for(int i=1;i<=16;i++){
            shade+=texture(depthMap,st+vec3(delta*sqrt(float(i)),-.00051));
            delta=mat2(-.737,.675,-.675,-.737)*delta;
        }
        shade*=.0625;
    }
    float occlusion=contact(p-vec3(0.,floorY,0.));
    vec3 col=paint*(vec3(.34,.38,.45)+vec3(.6,.541,.53)*shade)*occlusion;
    col*=.13+spot*.89;
    vec3 refl=room(reflect(ray,vec3(0,1,0)),.625);
    col+=refl*.032*sat(.28-d*.13)*occlusion;
    col+=vec3(.11,.12,.143)*glow*.23;
    vec2 delta=cells(xz*250.).rg-.5;
    vec3 reflected=textureLod(mirrorMap,uv+delta*.006,2.1).rgb;
    col+=linearize(reflected)*.21*(.61+fine*.45)*sat(1.-1.8*d);
    float fade=smoothstep(.47,1.31,d);
    return mix(col,hangar(ray),fade);
}
void main() {
    vec3 ray=normalize(rays*vec3(uv*2.-1.-shift,1.));
    vec3 col;
    gl_FragDepth=1.;
    float t=(floorY-eye.y)/min(-.0001,ray.y);
    vec3 p=eye+ray*t;
    if(ray.y<-.001 && t<5.) {
        col=bay(p,ray,t);
        vec4 clip=vp*vec4(p,1.);
        gl_FragDepth=clamp(clip.z/clip.w*.5+.5,0.,1.);
    } else col=hangar(ray);
    outColor=vec4(film(col),1.);
}
`;

// Low-overhead path for integrated GPUs. It uses the same scene, decals,
// contact poses and shadow maps, with a single lighting lobe.
export const fast = `#version 300 es
`+common+`
in vec3 world;
in vec3 face;
in vec3 local;
in vec2 uv;
in vec4 pigment;
flat in int finish;
flat in int instance;
flat in int section;
uniform int parts;
`+livery+`
uniform float fading[6];
uniform float countdown;
out vec4 outColor;
void main(){
    vec3 n=normalize(face);
    vec3 view=normalize(eye-world);
    if(dot(n,view)<0.)n=-n;
    float incidence=sat(dot(n,sun));
    vec3 st=(shadowVP*vec4(world,1.)).xyz*.5+.5;
    float lit=1.;
    if(max(abs(st.x-.5),abs(st.y-.5))<.493 && st.z<1.){
        lit=texture(depthMap,st-vec3(0.,0.,.00131));
    }else if(studio==0){
        vec3 q=(parkVP*vec4(world,1.)).xyz*.5+.5;
        if(max(abs(q.x-.5),abs(q.y-.5))<.5)lit=texture(parkMap,q-vec3(0.,0.,.0018));
    }
    vec3 c=pigment.rgb;
    float spec=0.,ao=1.;
    if(parts==1){
        if(fading[instance]>0. && hash(gl_FragCoord.xy)<fading[instance])discard;
        if(finish==8)c=texture(prints,vec3(1.-uv.x,uv.y,14.)).rgb;
        if(finish==5)c=team[instance];
        if(finish==9||finish==10){
            vec2 p=finish==9?vec2(.5-sign(local.x)*local.z/300.,clamp((21.-local.y)/46.,.0,.993)*.5):
                vec2(clamp(.5-local.z/304.,0.,1.),.75-local.x/300.);
            c=raceArt(p);
        }
        if(finish>=32)c=texture(prints,vec3(uv,printIndex())).rgb;
        if(finish==9||finish==10||finish==33){
            c+=clamp(c.r-max(c.g,c.b),0.,1.)*(team[instance]-vec3(1.,0.,0.));
        }
        if(finish==15)c.r+=.29+brake[instance]*1.3;
        float glossy=finish==1||finish==2||finish==6||finish==9||finish==10?1.:.09;
        spec=(pow(sat(dot(normalize(sun+view),n)),43.)*lit+.08*p5(1.-sat(dot(view,n))))*glossy;
        ao=.74+.26*sat(n.y+.32);
        if(phantom==1)c=mix(c,vec3(.18,.93,1.),.7);
    }else if(finish==16 || finish==17){
        vec2 p=world.xz;
        vec4 grit=cells(p*123.);
        c*=.98+.26*(grit.x-.5)+.22*(cells(p*13.).y-.5);
        if(finish==16){
            float s=uv.y, x=uv.x;
            float bend=clamp(1.7*pigment.a,-.27,.27);
            float t=x-bend-.082*sin(.84*s)-.061*sin(1.33*s+.31);
            c*=.94-.122*exp(-5.*t*t)+.196*(cells(vec2(t*86.,s*1.34)).b-.5);
            if(pigment.a*x>.164 && abs(x)>.814)
                c=mix(vec3(.873,.812,.707),vec3(.836,.185,.064),step(.49,fract(s*1.25)));
            if(s<.36)c=mix(vec3(.133,.118,.098),vec3(.942,.901,.813),mod(floor(x*11.)+floor(s/.178),2.));
            ao*=1.-.52*smoothstep(.854,1.,abs(x));
            vec3 diff=world-origin;
            ao*=1.-.782*exp(-dot(diff.xz,diff.xz)*48.-max(0.,-diff.y-.08)*14.);
        }
    }else if(finish==18)c=mix(c,vec3(.989,.597,.077),step(.75,fract(uv.x*.392)));
    else if(finish>=32)c=texture(prints,vec3(uv,float(finish-32))).rgb;
    else if(finish==20)c*=mix(.45,1.31,uv.y);
    else if(finish==22)c=countdown>0.?vec3(1.,.073,.04):vec3(.13,1.,.39);
    vec3 light=mix(vec3(.277,.197,.16),vec3(.45,.524,.614),n.y*.5+.5);
    light+=vec3(1.211,1.04,.89)*lit*incidence;
    vec3 result=linearize(c)*light*ao+spec;
    if(studio==0) result=haze(result,world,.0067);
    outColor=vec4(film(result),1.);
}
`;
export const sky = `#version 300 es
`+common+`
in vec2 uv;
uniform mat3 rays;
uniform vec2 shift;
out vec4 outColor;
void main(){
    vec3 ray=normalize(rays*vec3(uv*2.-1.-shift,1.));
    vec2 p=ray.xz/(max(0.,ray.y)+.15)*2.65;
    float cover=.54*noise(p)+.31*noise(p*2.7)+.15*noise(p*5.7);
    vec3 col=mix(sky(ray),vec3(1.35,1.38,1.51),smoothstep(.525,.754,cover)*smoothstep(.03,.24,ray.y));
    outColor=vec4(film(col),1.);
}
`;

