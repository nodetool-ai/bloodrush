// Chase camera, +Z down the line. Distances are in metres.
uniform float time, aspect, travel, screenHeight, rowOffset;
uniform vec3 eye;
uniform vec4 board;
uniform vec3 swell; // radius, half height, lip phase at the board
uniform sampler2D grain, tide, sections;
uniform vec4 motion; // clearance, pitch, camera roll, landing impulse
uniform float speed;
uniform vec4 track[21]; // previous board centre and turn at 25 cm intervals
const float pi=3.14159265;
const vec3 sun=vec3(.39,.17,.905);

const float clipScale=1.0003, clipOffset=.12;
float viewDepth(float z){return clipOffset/(clipScale+1.-2.*z);}
mat2 turn2(float a){return mat2(cos(a),sin(a),-sin(a),cos(a));}
float focal(){return 1.38-.036*(speed-6.7);}
float lookAhead(){
    // Follow more tightly on narrow displays during a cross-face turn.
    return (board.x-eye.x)/(-eye.z)*mix(.91,.18,smoothstep(.55,1.5,aspect));
}
vec4 project(vec3 p){
    vec3 d=p-eye;
    vec2 view=turn2(motion.z)*vec2((d.x-d.z*lookAhead())*focal(),d.y*focal()+d.z*.13);
    return vec4(view.x/aspect,view.y,d.z*clipScale-clipOffset,d.z);
}
vec2 pool(vec2 p){
    vec2 uv=vec2(72.5,38.5+rowOffset)/vec2(144.,96.)+p/vec2(20.16,13.44);
    vec2 edge=smoothstep(vec2(4.),vec2(8.,5.3),abs(p));
    return textureLod(tide,uv,0.).xy*(1.-edge.x)*(1.-edge.y);
}

vec4 trail(float z){
    float index=clamp(-z*4.,0.,19.999);
    int i=int(index);
    return mix(track[i],track[i+1],fract(index));
}
float boardSlope(){
    float x=min(board.x,0.);
    return swell.y*x/(swell.x*sqrt(swell.x*swell.x-x*x));
}

// The foot of the wave stays in place as the lip spills. The arc above the
// shoulder continues on a falling trajectory instead of curling under itself.
struct Section {
    float rx;
    float ry;
    float end;
    float detail;
    float wind;
    float skew;
};
Section section(float z){
    // CPU and GPU share the same world-space reef and breaking front.
    vec4 shape=textureLod(sections,vec2((z*8.+40.5)/385.,.5),0.);
    float detail=1.-smoothstep(8.,34.,z);
    float height=shape.y*(1.-.93*smoothstep(20.,103.,z));
    float phase=mix(shape.z,1.52,smoothstep(23.,42.,z));
    // Wind and interference push the crest ahead of its base in patches.
    float skew=detail*(.89*(shape.w-.46)+.32*sin(.57*(z+travel)+time*.65));
    return Section(shape.x,height,phase,detail,shape.w,skew);
}
vec2 profile(Section w,float a){
    if(a<=pi) return vec2(-w.rx*sin(a)+w.skew*smoothstep(1.13,pi,a),w.ry*(1.-cos(a)));
    float t=a-pi;
    return vec2(w.skew+w.rx*t*inversesqrt(1.+.64*t*t),w.ry*(2.-t*t*(.5+.09*t)));
}
vec2 tangent(Section w,float a){
    if(a<=pi){
        float u=clamp((a-1.13)/(pi-1.13),0.,1.);
        return normalize(vec2(-w.rx*cos(a)+6.*u*(1.-u)*w.skew/(pi-1.13),w.ry*sin(a)));
    }
    float t=a-pi, d=inversesqrt(1.+.64*t*t);
    return normalize(vec2(w.rx*d*d*d,-w.ry*t*(1.+.27*t)));
}

// The same contact function is used by the board, the wake and the water.
// Blend the local tangent across the rails rather than flattening the trough.
float contact(float x,float z,float y){
    vec2 d=vec2(x-board.x,z);
    vec2 axis=vec2(sin(board.z),cos(board.z));
    float side=dot(d,vec2(axis.y,-axis.x));
    float along=dot(d,axis);
    float r=length(vec2(side/.51,along/1.49));
    float conform=(1.-smoothstep(.57,1.08,r))*(1.-smoothstep(0.,.28,motion.x));
    return mix(y,board.y+boardSlope()*d.x,conform);
}

float seaLevel(float x,float z){
    float f=z+travel;
    float swell1=.18*sin(x*1.12+time*1.72+f*.42)+.107*sin(f*1.15+x*.44-time*1.4);
    float swell2=.049*sin(x*2.38-f*1.04+time*2.1)+.027*sin(f*2.82+x*2.12-time*3.);
    float dist=max(z,x*1.65);
    return smoothstep(.5,8.,x)*(swell1*(1.-smoothstep(21.,52.,dist))+
           swell2*(1.-smoothstep(6.,19.,dist)));
}
float surface(float x, float z, Section w){
    float n=min(x,0.)/w.rx;
    return w.ry*(1.-sqrt(max(.001,1.-n*n)))+seaLevel(x,z)+pool(vec2(x,z)).x*.46;
}

// u<0 is horizontal distance. 0..1 is the inner face. The last rows
// roll over the leading edge and form the rounded back of the crest.
vec3 wave(float u,float z,Section w,out float arc){
    float a=clamp(u,0.,1.)*w.end;
    vec2 p=profile(w,a);
    p.x-=min(u,0.);
    arc=u<0.?u:a*3.;
    vec2 dir=tangent(w,a);
    vec2 outwards=vec2(-dir.y,dir.x);
    float edge=smoothstep(.75,1.,u);
    float t=z+travel;
    // Band-limit mesh displacement. Shorter ripples live in the normal map.
    float chop=.032*sin(arc*2.55+t*1.53-time*3.1)
              +.021*sin(arc*3.62-t*2.37-time*4.3)
              +.014*sin(arc*4.31+t*3.6-time*5.6);
    // Crossing chop roughens the face in gusts without moving the board patch.
    float squall=textureLod(grain,vec2(arc*.088-time*.15,t*.115),3.).b-.5;
    chop=chop*(.62+w.wind)+squall*(.05+.19*w.wind);
    float wobble=(.43+1.64*w.wind)*(.075*sin(t*4.3+time*1.8)+.043*sin(t*7.13-arc*1.6));
    if(edge>0.){
        float scallop=textureLod(grain,vec2(t*.31,time*.12),3.).b-.5;
        p+=dir*scallop*.47*edge*w.detail;
    }
    p-=outwards*(chop*(1.+edge*.7)+wobble*edge)*w.detail*(1.-smoothstep(5.,12.,-u));
    if(u>1.){
        float turn=min(u-1.,1.)*pi;
        float radius=mix(.21,.105,smoothstep(2.3,4.87,a));
        p+=radius*(dir*sin(turn)+outwards*(1.-cos(turn)));
        float back=max(0.,u-2.);
        p+=back*(outwards*.24-dir*.53);
        arc+=turn*radius+back;
    }
    if(a<1.6 && u<=1.){
        p.y+=seaLevel(p.x,z)+.46*pool(vec2(p.x,z)).x*(1.-smoothstep(.75,1.6,a));
        if(p.x>.42 && p.x<7.4){
            // A tumbling ridge of aerated water forms at the plunge point.
            float hit=1.-smoothstep(.0,.94,profile(w,w.end).y);
            float centre=profile(w,4.87).x-.18+.12*sin(3.1*t);
            float ridge=1.-smoothstep(.0,1.05,abs(p.x-centre));
            p.y+=hit*ridge*(.19+.22*w.wind+.11*sin(6.7*t+p.x*4.)+.06*sin(4.3*t-7.5*p.x));
        }
        // An oblique rebound crosses the open shoulder after a plunge.
        float side=smoothstep(.25,4.,p.x)*(1.-smoothstep(6.,15.,p.x));
        float group=sin(.63*t-.84*time+.41*p.x);
        float surge=sin(p.x*1.76+t*.91-2.67*time+1.3*group+2.*squall);
        float strength=(.13+.31*w.wind)*(.64+.36*group);
        p.y+=side*w.detail*strength*surge*(.73+.27*surge);
        if(a<1.45)p.y=contact(p.x,z,p.y);
    }
    return vec3(p,z);
}
