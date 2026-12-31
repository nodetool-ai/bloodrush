import {floatTexture,geometry,scenePrograms,shaderSource} from "../../platforms/web/gl.mjs";
import {depthTarget} from "../../platforms/web/depth.mjs";
import {whitewater} from "../../platforms/web/whitewater.mjs";
import {makeSurfer,surferVertex,surferFragment} from "./surf-common.js";
import {rippleTexture} from "../../platforms/web/water-texture.mjs";

export async function scene(canvas,mesh,foam){
  const g=canvas.getContext("webgl2",{alpha:true,antialias:false,depth:false});
  if(!g)throw Error("WebGL 2 required");
  const shared="#version 300 es\nprecision highp float;\nprecision highp sampler2D;\n"+
    await shaderSource("sea.glsl");
  const program=scenePrograms(g,shared,{grain:0,tide:1,sceneDepth:2,sections:3},s=>({
    time:s.time, travel:s.travel, aspect:canvas.width/canvas.height, eye:s.eye, board:s.board,
    swell:s.swell.subarray(0,3), screenHeight:canvas.height, track:s.track, rowOffset:s.offset,
    motion:[s.air,s.pitch,s.bank,s.landing], speed:s.speed,
  }));
  let seed=93;
  function rand(){seed=(Math.imul(seed,1664525)+1013904223)>>>0;return seed/4294967296;}
  const sections=floatTexture(g,3,385,1);
  rippleTexture(g,0,rand);
  const surface=floatTexture(g,1,144,96,2);
  const target=depthTarget(g);
  const bubbles=await whitewater(g,program,foam,{
    centre:[4,9],
    position:`
    float arc=patchData.x;
    float z=patchData.y;
    Section w=section(z);
    float ignored;
    float u=arc<0.?arc:arc/(3.*w.end);
    if(u>1.05||z< -4.1){gl_Position=vec4(2.,2.,2.,1.);gl_PointSize=1.;return;}
    u=min(1.,u);
    vec3 loc=wave(u,z,w,ignored);
    vec2 dir=tangent(w,max(0.,u)*w.end);
    loc.xy+=vec2(dir.y,-dir.x)*(life.y+.022);
    float lensPixels=screenHeight*focal();
  `
  });
  const sky=program(`
  out vec2 ray;
  void main(){
    vec2 p=vec2(gl_VertexID==1?3.:-1.,gl_VertexID==2?3.:-1.);
    ray=(turn2(-motion.z)*vec2(p.x*aspect,p.y)-vec2(0.,.13))/focal()+vec2(lookAhead(),0.);
    gl_Position=vec4(p,.99999,1.);
  }`,`
  in vec2 ray;out vec4 color;
  void main(){
    vec3 v=normalize(vec3(ray,1.));
    float glow=length(v-sun);
    vec3 c=mix(vec3(1.,.823,.647),vec3(.16,.53,.81),smoothstep(.0,.56,v.y));
    vec2 uv=v.xz/(abs(v.y)+.07)*.118+time*.001;
    float clouds=texture(grain,uv).b*.7+texture(grain,uv*2.7).b*.3;
    c=mix(c,vec3(1.,.94,.83),smoothstep(.39,.75,clouds)*.76);
    c+=vec3(1.,.69,.36)*(.047/(glow+.041)+1.-smoothstep(.022,.026,glow));
    float ridge=(texture(grain,vec2(ray.x*.64,.37)).b*.22+.03)*smoothstep(.14,.92,ray.x);
    vec3 land=mix(vec3(.18,.31,.36),vec3(.77,.74,.66),exp(-max(0.,ray.y)*10.));
    c=mix(c,land,1.-smoothstep(ridge-.002,ridge+.002,ray.y));
    if(ray.y<0.)c=mix(vec3(.30,.58,.64),vec3(.81,.85,.82),exp(ray.y*44.));
    color=vec4(c,1.);
  }`);
  const sea=program(`
  layout(location=0) in vec2 grid;
  out vec3 pos;out vec3 normal;out vec3 coord;out vec2 breaking;
  void main(){
    float u=grid.x,z=grid.y;
    Section w=section(z);
    float arc,unused;
    pos=wave(u,z,w,arc);
    float stepU=u<0.?.044:u>1.?.065:.003;
    vec3 du=wave(u+stepU,z,w,unused)-wave(u-stepU,z,w,unused);
    vec3 dz=wave(u,z+.048,section(z+.048),unused)-wave(u,z-.048,section(z-.048),unused);
    normal=normalize(cross(du,dz));
    coord=vec3(arc,max(0.,(1.-u)*w.end*3.),profile(w,w.end).y);
    breaking=vec2(profile(w,4.87).x,w.wind);
    gl_Position=project(pos);
  }`,bubbles.shader+await shaderSource("barrel.frag"),bubbles.units);
  const grid=[],indices=[];
  // Densest near the player. Keep one vertex row exactly on the crest and
  // wrap the remaining rows over the edge rather than ending on an open quad.
  const columns=[];
  for(let i=72;i>0;i--)columns.push(-i*.071-168*(i/72)**7);
  for(let i=0;i<=126;i++)columns.push(i/126);
  for(let i=1;i<=12;i++)columns.push(1+i/12);
  for(let i=1;i<=5;i++)columns.push(2+i/5);
  const width=columns.length,nz=284;
  for(let j=0;j<=nz;j++){
    const f=j/nz,z=-4.3+19*f+164*f**10;
    for(let i=0;i<width;i++){
      grid.push(columns[i],z);
      const k=j*width+i;
      if(i+1<width&&j<nz)indices.push(k,k+1,k+width,k+1,k+width+1,k+width);
    }
  }
  const water=geometry(g,grid,[2]);
  g.bindBuffer(g.ELEMENT_ARRAY_BUFFER,g.createBuffer());
  g.bufferData(g.ELEMENT_ARRAY_BUFFER,new Uint16Array(indices),g.STATIC_DRAW);
  // Independent seeds for launch time, travel down the line and velocity.
  const spray=program(`
  layout(location=0) in vec4 seed;
  layout(location=1) in vec2 velocity;
  out float opacity,depthFade;
  out vec2 offset;
  void main(){
    float age=fract(seed.x+time*(.79+velocity.x*.66));
    float z=mod(seed.y*26.-travel+4.,26.)-4.;
    Section w=section(z);
    float unused;
    vec3 p=wave(1.,z,w,unused);
    float radius=.016+seed.z*seed.z*.233;
    float impact=1.-smoothstep(.0,1.12,profile(w,w.end).y);
    float lift=velocity.y;
    opacity=.53;
    if(seed.w<.38){
      // Droplets carried off the lip in the direction of the sheet.
      vec2 launch=tangent(w,w.end);
      p.xy+=age*(launch*(.76+velocity.x)+vec2(1.7*lift-1.08,.7*lift));
      p.y-=3.7*age*age;
      // Mix fine falling drops with small drifting clumps of whitewater.
      if(seed.z<.7){
        radius=.003+seed.z*.032;
      }else{
        p.x-=age*.23;
        radius*=1.24;
        opacity=.24;
      }
      opacity*=(1.-impact)*smoothstep(-2.8,-.25,z);
    }else if(seed.w<.51){
      // Wind peels mist from the highest crest, even after the lip falls.
      p=wave(min(1.,pi/w.end),z,w,unused);
      p.x+=age*(lift*2.9-1.6-2.2*w.wind);
      p.y+=age*(2.+velocity.x*1.7)-age*age*2.5;
      radius*=2.38;
      opacity=.065+.24*w.wind;
    }else if(seed.w<.82){
      float burst=textureLod(grain,vec2((z+travel)*.082,time*.35),3.).b;
      float dx=age*(lift*4.8-2.65)*(.67+.79*burst);
      p.x=profile(w,min(w.end,4.87)).x+dx-.25;
      p.y=.26+age*(velocity.x*3.4+.41+w.wind*1.62+1.83*burst)-4.9*age*age;
      opacity=(.16+.54*burst)*impact*smoothstep(-3.,.03,z);
      radius*=2.38;
    }else{
      age=fract(seed.x+time*2.59);
      float side=velocity.x>.5?1.:-1.;
      p.z=-.49-age*2.83;
      vec4 path=trail(p.z);
      float fan=path.w*(side*path.y<0.?1.:.34);
      p.x=path.x+side*(.14+age*(lift+.38+abs(path.y)*.77+fan*1.34));
      Section under=section(p.z);
      float base=contact(p.x,p.z,surface(max(p.x,-.89*under.rx),p.z,under));
      p.y=base+.028+age*(.47+seed.y*1.36+abs(path.y)*1.21+fan*2.7)-1.93*age*age;
      opacity=.5;
      radius=.002+seed.z*seed.z*.012;
      if(seed.z>.88){
        radius=.053+seed.x*.095;
        opacity=.086;
      }
      radius*=1.+fan*1.7;
      opacity*=path.z;
    }
    opacity*=sin(age*pi)*smoothstep(-3.78,-1.58,p.z)*smoothstep(-.05,.14,p.y);
    offset=seed.xy;
    depthFade=max(.035,radius*1.35);
    gl_Position=project(p);
    gl_PointSize=clamp(radius*screenHeight*focal()/max(.1,gl_Position.w),1.,112.);
  }`,`
  uniform sampler2D sceneDepth;
  in float opacity,depthFade;in vec2 offset;out vec4 color;
  void main(){
    // Invert the projection of the opaque surface at this exact pixel.
    float z=texelFetch(sceneDepth,ivec2(gl_FragCoord.xy),0).r;
    float gap=viewDepth(z)-1./gl_FragCoord.w;
    float fade=smoothstep(0.,depthFade,gap);
    vec2 p=gl_PointCoord-.5;
    float alpha=max(0.,1.-4.*dot(p,p));
    vec4 pattern=texture(grain,offset+gl_PointCoord*.52);
    float flecks=clamp(pattern.b*1.56-.43+pattern.a*.22,0.,1.);
    color=vec4(.9,.98,1.,alpha*alpha*opacity*fade*(.06+1.87*flecks));
  }`);
  const particleCount=16800;
  const drops=geometry(g,Array.from({length:particleCount*6},rand),[4,2]);
  const body=program(surferVertex+`
  void main(){
    float yaw=board.z;
    mat2 turn=mat2(cos(yaw),-sin(yaw),sin(yaw),cos(yaw));
    vec3 p=point;
    // The tail sits in the water. Only the nose lifts during a turn.
    p.y+=.115*abs(yaw)*max(p.z,0.)*max(p.z,0.)+.014*p.z;
    p.yz=turn2(-motion.y)*p.yz;
    p.xz=turn*p.xz;
    // Keep both feet on the local tangent as the board turns up the face.
    float tilt=atan(boardSlope())*(1.-.68*smoothstep(.0,.8,motion.x))-yaw*.084;
    mat2 roll=mat2(cos(tilt),sin(tilt),-sin(tilt),cos(tilt));
    p.xy=roll*p.xy;
    p+=vec3(board.x,board.y+.002+motion.x,0.);
    vec3 n=norm;
    n.yz=turn2(-motion.y)*n.yz;n.xz=turn*n.xz;n.xy=roll*n.xy;
    localPos=point;
    worldPos=p;
    worldNormal=n;
    cloth=material;
    gl_Position=project(p);
  }`,surferFragment);
  const figure=makeSurfer(g,mesh);
  g.enable(g.DEPTH_TEST);
  return (s,field)=>{
    const scale=Math.min(1.5,devicePixelRatio,1350/innerWidth,900/innerHeight);
    const w=Math.round(innerWidth*scale),h=Math.round(innerHeight*scale);
    if(canvas.width!==w||canvas.height!==h){canvas.width=w;canvas.height=h;}
    sections(s.sections);
    surface(field);
    bubbles.deposit(s);
    g.viewport(0,0,w,h);
    target.begin(w,h);
    g.clear(g.COLOR_BUFFER_BIT|g.DEPTH_BUFFER_BIT);
    sky(s);g.bindVertexArray(null);g.drawArrays(g.TRIANGLES,0,3);
    sea(s);g.bindVertexArray(water.vao);g.drawElements(g.TRIANGLES,indices.length,g.UNSIGNED_SHORT,0);
    body(s);figure();
    target.resolve();
    g.enable(g.BLEND);g.blendFuncSeparate(g.SRC_ALPHA,g.ONE_MINUS_SRC_ALPHA,g.ONE,g.ONE_MINUS_SRC_ALPHA);
    bubbles.draw(s);
    spray(s);g.bindVertexArray(drops.vao);g.drawArrays(g.POINTS,0,particleCount);
    g.disable(g.BLEND);
  };
}
