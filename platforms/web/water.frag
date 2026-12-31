#version 300 es
precision highp float;
uniform highp sampler2D field;
uniform float time;
uniform float offset;
uniform float course,shoreWidth;
in vec2 uv;
out vec4 color;

float hash(vec2 p) {
    vec3 q = fract(p.xyx * vec3(.1031,.1030,.0973));
    q += dot(q,q.yzx+33.33);
    return fract((q.x+q.y)*q.z);
}
float noise(vec2 p) {
    vec2 i=floor(p), f=fract(p);
    f=f*f*(3.-2.*f);
    return mix(mix(hash(i),hash(i+vec2(1,0)),f.x),
               mix(hash(i+vec2(0,1)),hash(i+1.),f.x),f.y);
}
vec4 readCell(vec2 p) { return texture(field,p/vec2(textureSize(field,0))); }
float ripple(vec2 p) {
    return .012*noise(p*vec2(.55,1.3)+time*.8)
          +.006*noise(p*vec2(1.7,2.4)-time*1.3);
}
float heightAt(vec2 p) {
    vec4 c=readCell(p);
    return c.x+ripple(p)*smoothstep(.0,.2,c.y);
}
void main() {
    vec2 p=uv*vec2(textureSize(field,0))+vec2(0.,offset);
    vec4 c=readCell(p);
    vec2 dx=vec2(.65,0), dz=dx.yx;
    vec2 slope=vec2(heightAt(p+dx)-heightAt(p-dx),heightAt(p+dz)-heightAt(p-dz));
    vec3 n=normalize(vec3(-slope,.135));
    vec3 sun=normalize(vec3(-.36,-.55,.77));
    float light=max(0.,dot(n,sun));
    vec2 q=p-n.xy*min(4.,c.y*4.);
    float grit=noise(q*4.)*.35+noise(q*1.1)*.35+noise(q*.32)*.3;
    float bed=readCell(q).w;
    vec3 sand=vec3(.96,.84,.60)*(.55+.75*grit);
    vec3 rock=mix(vec3(.09,.13,.14),vec3(.5,.47,.39),grit);
    vec3 floorColor=mix(sand,rock,smoothstep(.04,.18,bed+grit*.15));
    // Warp the refracted seabed and approximate light focusing.
    vec2 ray=q+n.xy*2.;
    float focus=abs(dFdx(ray.x)*dFdy(ray.y)-dFdx(ray.y)*dFdy(ray.x))*81.;
    float caustic=min(2.,1./(.4+focus));
    vec3 trans=exp(-c.y*vec3(5.2,1.85,1.45));
    vec3 water=mix(vec3(.012,.22,.29),vec3(.045,.65,.68),exp(-c.y*2.));
    vec3 col=mix(water,floorColor*(.66+.47*caustic),trans);
    vec3 view=normalize(vec3(.26,.34,1.));
    float fresnel=.025+.975*pow(1.-max(0.,dot(n,view)),5.);
    float glint=max(0.,dot(n,normalize(sun+view)));
    col=mix(col,vec3(.69,.88,1.),fresnel)+vec3(1.,.96,.81)*pow(glint,480.)*1.05;
    float froth=smoothstep(.02,.35,c.z*(.25+noise(p*3.+time)));
    col=mix(col,vec3(.92,.99,1.),froth);
    vec3 land=floorColor*(.35+.9*light)*(.72+.56*noise(p*3.));
    if(course>=0. && shoreWidth>=0. && abs(p.x-.5*float(textureSize(field,0).x))>shoreWidth){
        vec2 beach=p+vec2(0.,course);
        float grain=noise(beach*3.);
        float shade=noise(beach*.17);
        land=vec3(1.,.79,.48)*(.77+.15*grain+.18*shade);
        land*=.78+.22*smoothstep(.0,.32,bed+shade*.15);
        float fringe=smoothstep(.67,1.1,bed+shade*.65);
        land=mix(land,mix(vec3(.015,.18,.18),vec3(.11,.47,.23),shade)*(.72+.5*grain),fringe);
    }
    col=mix(land,col,smoothstep(.001,.055,c.y));
    color=vec4(col,1.);
}
