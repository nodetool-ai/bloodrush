import {FOOTPRINT} from './racing.mjs';
import {program} from './gl.mjs';

// A trail is a contact pair. A replay seek repopulates the last few seconds
// from immutable snapshots. Puff and grit positions are functions of age.
export class ContactTrails {
  constructor(gl, units, emit, maxCars) {
    this.gl=gl;
    this.emit=emit;
    this.pass=program(gl,throwVertex,throwFragment,units);
    this.records=new WeakMap();
    this.batch=new Float32Array(228*maxCars*4*FOOTPRINT);
    this.vao=gl.createVertexArray();
    this.buffer=gl.createBuffer();
    gl.bindVertexArray(this.vao);
    gl.bindBuffer(gl.ARRAY_BUFFER,this.buffer);
    gl.bufferData(gl.ARRAY_BUFFER,this.batch.byteLength,gl.DYNAMIC_DRAW);
    for(let i=0;i<5;i++){
      gl.enableVertexAttribArray(i);
      gl.vertexAttribPointer(i,4,gl.FLOAT,false,80,16*i);
      gl.vertexAttribDivisor(i,1);
    }
    gl.bindVertexArray(null);
  }
  draw(tape, index, frame, cam, tint=[0,0,0,0]) {
    if(index<1 || !tape || frame[0]<1)return;
    const gl=this.gl;
    let size=0, dust=0;
    for(let i=Math.max(1,index-227);i<=index;i++){
      const sample=tape[i];
      if(!sample || sample[0]===0)continue;
      let print=this.records.get(sample);
      if(!print){
        print=this.emit(tape[i-1],sample);
        this.records.set(sample,print);
      }
      this.batch.set(print,size);
      size+=print.length;
      if(index-i>70)dust=size;
    }
    if(!size)return;
    gl.bindVertexArray(this.vao);
    gl.bindBuffer(gl.ARRAY_BUFFER,this.buffer);
    gl.bufferSubData(gl.ARRAY_BUFFER,0,this.batch,0,size);
    gl.enable(gl.BLEND);
    gl.blendFunc(gl.SRC_ALPHA,gl.ONE_MINUS_SRC_ALPHA);
    gl.depthMask(false);
    this.pass({vp:cam.vp,eye:cam.eye,right:cam.x,up:cam.y,time:frame[0]/60,dustTint:tint,effect:0});
    for(let i=0;i<5;i++)gl.vertexAttribPointer(i,4,gl.FLOAT,false,80,16*i);
    gl.drawArraysInstanced(gl.TRIANGLES,0,6,size/FOOTPRINT);
    this.pass({effect:1});
    for(let i=0;i<5;i++)gl.vertexAttribPointer(i,4,gl.FLOAT,false,80,16*i+4*dust);
    gl.drawArraysInstanced(gl.TRIANGLES,0,18,(size-dust)/FOOTPRINT);
    gl.depthMask(true);
    gl.disable(gl.BLEND);
  }
  release(){
    this.gl.deleteBuffer(this.buffer);
    this.gl.deleteVertexArray(this.vao);
    this.pass.release();
  }
}

export const throwVertex = `#version 300 es
precision highp float;
layout(location=0) in vec4 a;
layout(location=1) in vec4 b;
layout(location=2) in vec4 speed;
layout(location=3) in vec4 normalA;
layout(location=4) in vec4 normalB;
uniform mat4 vp;
uniform vec3 eye;
uniform vec3 right;
uniform vec3 up;
uniform float time;
uniform int effect;
out vec2 uv;
out vec2 data;
out float seed;
flat out int kind;
float rand(float x) {return fract(sin(x)*49214.263);}
void main(){
    int k=gl_VertexID%6;
    int j=gl_VertexID/6;
    float t=k==1||k==2||k==4?1.:0.;
    float s=k==2||k==4||k==5?1.:-1.;
    float age=time-speed.w/60.;
    kind=effect==0?0:(j==0?1:2);
    seed=speed.w*1.135+normalB.w*39.54+float(j)*538.1;
    vec3 x;
    float r=rand(seed);
    float q=rand(seed+31.);
    float g=rand(seed+134.17);
    if(kind==0) {
        x=mix(a.xyz,b.xyz,t)+s*mix(normalA.xyz,normalB.xyz,t);
        uv=vec2(t,s);
        data=vec2(a.w*(1.-smoothstep(1.58,3.8,age)),age);
    } else {
        vec2 corner=vec2(t*2.-1.,s);
        uv=corner;
        float alpha=0.;
        float size=0.;
        vec3 dir=normalize(normalB.xyz);
        age+=.009;
        if(kind==1){
            float lifetime=.56+.57*r;
            float u=age/lifetime;
            float drift=(1.-exp(-3.1*age))*.32;
            x=b.xyz+speed.xyz*drift+dir*(q-.5)*(.055+age*1.05);
            x+=vec3(.17*age,-.008+.063*age,0.);
            size=(.041+g*.055+(.29+.35*r)*age)*(.84+b.w*.69);
            // A chase lens sits inside the rear wake. Fade the large
            // translucent puffs near the lens, leaving individual grit.
            alpha=b.w*.305*(1.-smoothstep(.0,.97,u))*smoothstep(.23,1.12,distance(eye,x));
        } else {
            vec3 velocity=speed.xyz*vec3(1.,.79+r*.58,1.)+dir*(g-.5)*2.65;
            x=b.xyz+velocity*age;
            x.y+=.004-4.905*age*age;
            size=(.0022+.0044*q)*(.64+b.w);
            alpha=min(1.,b.w*2.7)*(1.-smoothstep(.19,.43,age))*smoothstep(-.02,.024,x.y-b.y);
            alpha*=smoothstep(.105,.314,distance(eye,x));
            float angle=q*5.2+age*(4.+12.*r);
            corner=mat2(cos(angle),sin(angle),-sin(angle),cos(angle))*corner*vec2(.57+.36*g,1.);
        }
        x+=(right*corner.x+up*corner.y)*size;
        data=vec2(alpha,g);
    }
    gl_Position=vp*vec4(x,1.);
    if(data.x<.006 || age<0.)gl_Position=vec4(0.,0.,2.,1.);
}
`;

export const throwFragment = `#version 300 es
precision highp float;
in vec2 uv;
in vec2 data;
in float seed;
flat in int kind;
uniform sampler2D noiseMap;
uniform vec4 dustTint;
out vec4 outColor;
void main(){
    float opacity=data.x;
    vec3 color=vec3(.202,.112,.067);
    if(kind==0){
        float band=1.-smoothstep(.1,.72,abs(sin(uv.y*8.6)));
        float marks=.73+.27*band*step(.22,fract(uv.x*2.4+uv.y*.21));
        opacity*=marks*(1.-smoothstep(.63,1.,abs(uv.y)));
    } else if(kind==1){
        vec2 n=uv+vec2(seed*.71,seed*.349);
        float f=texture(noiseMap,(n+uv*3.)/256.).r*.72+texture(noiseMap,(n+uv*11.)/256.).g*.28;
        float mask=1.-smoothstep(.061,1.,dot(uv,uv)+.35*(f-.5));
        opacity*=mask*(.3+.89*f);
        color=mix(vec3(.738,.502,.331),vec3(1.,.858,.674),.4*data.y+.54*f+.13*uv.y);
        color=mix(color,dustTint.rgb,dustTint.a);
    } else {
        float boundary=.68+.16*sin(4.*atan(uv.x,uv.y)+seed*1.17);
        opacity*=1.-smoothstep(boundary-.22,boundary,dot(uv,uv));
        color=vec3(.375,.214,.12)*(.53+data.y*.94+.39*uv.y);
    }
    outColor=vec4(color,opacity);
}
`;
