import {floatTexture,geometry,scenePrograms,shaderSource} from "../../platforms/web/gl.mjs";
import {depthTarget} from "../../platforms/web/depth.mjs";
import {whitewater} from "../../platforms/web/whitewater.mjs";
import {makeSurfer,surferVertex,surferFragment} from "./surf-common.js";
import {rippleTexture,randomStream} from "../../platforms/web/water-texture.mjs";
import {islands} from "./islands.js";

export async function ocean(canvas,mesh,foam){
  const g=canvas.getContext("webgl2",{alpha:true,antialias:false,depth:false});
  if(!g)throw Error("WebGL 2 required");
  const shared="#version 300 es\nprecision highp float;\nprecision highp sampler2D;\n"+
    await shaderSource("open.glsl");
  const shores=new Float32Array(9*4);
  const program=scenePrograms(g,shared,{grain:0,tide:1,depth:2},s=>({
    eye:s.eye, lens:[s.yaw,s.tilt,s.bank,1.52-.013*s.speed],
    rider:[s.heading,s.board[1],s.air,s.landing], pose:[s.pitch,s.roll,s.turn],
    aspect:canvas.width/canvas.height, pixels:canvas.height, time:s.time,
    origin:[s.x%8000,s.z%8000], cell:s.offset, bands:s.waves, isles:shores, track:s.trail,
  }));
  const rand=randomStream(79);
  rippleTexture(g,0,rand);
  const surface=floatTexture(g,1,144,96,2);
  const target=depthTarget(g);
  const bubbles=await whitewater(g,program,foam,{
    viewDepth:".14/(2.00018-2.*z)",
    position:`
    vec2 p=patchData.xy;
    vec4 wave=swell(p,shore(p));
    vec3 loc=vec3(p.x,wave.x+.52*pool(p).x+life.y+.022,p.y);
    float lensPixels=pixels*lens.w;
  `
  });
  const atmosphere=`vec3 skyColor(vec3 v) {
    float h=max(.0,v.y);
    float glow=length(v-sun);
    float gold=exp(-2.2*glow);
    vec3 base=horizon(v);
    vec3 c=mix(base,vec3(.075,.395,.72),1.-exp(-3.3*h));
    vec2 uv=v.xz/(h+.026)*.068+time*.0009;
    vec4 detail=texture(grain,uv);
    float cloud=.61*detail.b+.27*texture(grain,uv*2.9).b+.12*texture(grain,uv*8.).b;
    float cover=smoothstep(.454,.73,cloud)*smoothstep(.0,.08,h);
    vec3 light=mix(vec3(.64,.735,.81),vec3(1.,.975,.916),1.-smoothstep(.49,.72,cloud)+gold);
    c=mix(c,light,cover*.88);
    c+=vec3(1.,.724,.376)*(.043/(glow+.041)+.12*gold+1.-smoothstep(.021,.024,glow));
    c=mix(base,c,smoothstep(.0,.049,h));
    return c;
}
`;
  const sky=program(`
  out vec2 screen;
  void main(){
    screen=vec2(gl_VertexID==1?3.:-1.,gl_VertexID==2?3.:-1.);
    gl_Position=vec4(screen,.99999,1.);
  }`,atmosphere+`
  in vec2 screen;
  out vec4 color;
  void main(){
    vec3 v=skyRay(screen);
    color=vec4(skyColor(v),1.);
  }`);
  const terrain=program(`
  layout(location=0) in vec3 point;
  layout(location=1) in float kind;
  uniform vec2 centre;
  out vec3 local;
  out vec3 pos;
  flat out float material;
  void main(){
    local=point;pos=point+vec3(centre.x,0.,centre.y);material=kind;
    gl_Position=project(pos);
  }`,atmosphere+`
  in vec3 local;
  in vec3 pos;
  flat in float material;
  out vec4 color;
  void main(){
    vec3 n=normalize(cross(dFdx(pos),dFdy(pos)));
    if(dot(n,eye-pos)<0.)n=-n;
    // Project on all three planes so steep walls keep their texture scale.
    vec3 blend=n*n;
    vec2 p=local.xz*.78+local.y*.29;
    float foliage=texture(grain,p*.025).b;
    float rock=dot(blend,vec3(texture(grain,local.zy*vec2(.19,.084)).b,
             texture(grain,local.xz*.21).b,texture(grain,local.xy*vec2(.19,.084)).b));
    float fine=dot(blend,vec3(texture(grain,local.zy*.83).b,
             texture(grain,local.xz*.83).b,texture(grain,local.xy*.83).b));
    float moss=smoothstep(.21,.6,n.y+.66*(foliage-.42)+1.2*(rock-.49)+.81*(fine-.5));
    vec3 stone=mix(vec3(.049,.067,.088),vec3(.46,.395,.325),rock*rock);
    vec3 leaves=mix(vec3(.006,.077,.057),vec3(.25,.462,.119),foliage*.62+.61*(fine-.29));
    vec3 land=mix(stone,leaves,moss);
    float edge=smoothstep(.38,1.6,pos.y+.41*rock);
    land=mix(vec3(.94,.796,.546)*(.74+.4*fine),land,edge);
    if(material>.5)land=material>1.5?leaves:stone*.59;
    float diffuse=.61+.83*max(0.,dot(n,sun))+.57*(fine-.5);
    land*=diffuse;
    vec3 bg=skyColor(normalize(pos-eye));
    color=vec4(mix(mist(land,pos),bg,smoothstep(196.,416.,length(pos-eye))),1.);
  }`);
  const drawLand=islands(g,terrain,terrain.loc("centre"),mesh);
  const sea=program(`
  layout(location=0) in vec2 grid;
  out vec3 pos;
  out vec2 slope;
  out vec3 surf;
  void main(){
    float d=shore(grid);
    vec4 w=swell(grid,d);
    float h=w.x+.52*pool(grid).x;
    vec2 local=rot(rider.x)*grid;
    float contact=(1.-smoothstep(.52,1.22,length(local/vec2(.47,1.25))))*
      (1.-smoothstep(.0,.28,rider.z));
    float plane=rider.y+local.y*tan(pose.x-.045)+local.x*tan(pose.y);
    h=mix(h,plane,contact);
    pos=vec3(grid.x,h,grid.y);
    slope=w.yz;
    surf=vec3(w.w,d,w.x);
    gl_Position=project(pos);
  }`,bubbles.shader+await shaderSource("open.frag"),bubbles.units);
  // A continuous grid follows the board, from 10 cm underfoot to the horizon.
  const grid=[],indices=[],n=125;
  const coord=i=>i*.104+610*(i/n)**9;
  for(let j=-n;j<=n;j++)for(let i=-n;i<=n;i++){
    const k=grid.length/2,b=k+n*2+1;
    grid.push(coord(i),coord(j));
    if(i<n && j<n)indices.push(k,k+1,b,k+1,b+1,b);
  }
  const water=geometry(g,grid,[2]);
  g.bindBuffer(g.ELEMENT_ARRAY_BUFFER,g.createBuffer());
  g.bufferData(g.ELEMENT_ARRAY_BUFFER,new Uint16Array(indices),g.STATIC_DRAW);
  const body=program(surferVertex+`
  vec3 orient(vec3 p){
    p.yz=rot(-pose.x)*p.yz;
    p.xy=rot(pose.y)*p.xy;
    p.xz=rot(-rider.x)*p.xz;
    return p;
  }
  void main(){
    vec3 p=point;
    p.y+=.063*max(.0,p.z)*max(.0,p.z);
    p=orient(p)+vec3(0.,rider.y+rider.z+.022,0.);
    vec3 n=normalize(orient(norm));
    localPos=point;
    worldPos=p;
    worldNormal=n;
    cloth=material;
    gl_Position=project(p);
  }`,surferFragment);
  const figure=makeSurfer(g,mesh);
  const spray=program(`
  layout(location=0) in vec4 seed;
  uniform vec4 track[32];
  out float opacity,soft;
  out vec2 uv;
  void main(){
    float age=fract(seed.x+time*(1.35+.76*seed.z));
    float radius=.007+.021*seed.y;
    vec2 point;
    float lift;
    if(gl_VertexID<3500){
      float frame=age*30.;
      int i=int(frame);
      vec4 path=mix(track[i],track[i+1],fract(frame));
      float side=seed.w>.5?1.:-1.;
      float fan=abs(pose.z)*(.53-.41*side*sign(pose.z))+rider.w;
      point=path.xy+rot(-path.z)*vec2(side*(.15+age*(.49+seed.z*1.31+fan*1.57)),-.48);
      lift=age*(.57+seed.y*1.12+fan*2.05)-1.9*age*age;
      opacity=.76*path.w;
      if(seed.y>.82){radius*=4.6;opacity*=.27;}
    }else{
      // Sample persistent, wind-advected droplets on independently moving peaks.
      float range=gl_VertexID<9800?40.:100.;
      point=mod(seed.yz*range-origin+vec2(4.3,1.72)*time,range)-range*.5;
      point+=age*vec2(1.7*seed.w,.43);
      lift=age*(1.24+seed.w*2.31)-3.4*age*age;
      radius=seed.x<.19?.089+seed.w*.21:.005+seed.w*seed.w*.059;
      opacity=(seed.x<.19?.32:.69)*(1.-smoothstep(.36,.5,length(point)/range));
    }
    vec4 w=swell(point,shore(point));
    if(gl_VertexID>=3500)opacity*=smoothstep(.315,.6,w.w);
    vec3 p=vec3(point.x,w.x+.52*pool(point).x+lift+.055,point.y);
    gl_Position=project(p);
    opacity*=sin(pi*age)*smoothstep(.85,2.1,gl_Position.w);
    soft=max(.035,radius*1.25);
    uv=seed.zw;
    gl_PointSize=clamp(radius*pixels*lens.w/max(.1,gl_Position.w),1.,96.);
  }`,`
  uniform sampler2D depth;
  in float opacity,soft;
  in vec2 uv;
  out vec4 color;
  void main(){
    float z=texelFetch(depth,ivec2(gl_FragCoord.xy),0).r;
    float gap=.14/(2.00018-2.*z)-1./gl_FragCoord.w;
    float fade=smoothstep(.0,soft,gap);
    vec2 p=gl_PointCoord-.5;
    float a=max(.0,1.-4.*dot(p,p));
    float graininess=texture(grain,uv+gl_PointCoord*.52).b;
    color=vec4(.9,.985,1.,a*a*opacity*fade*max(.0,graininess*2.-.42));
  }`);
  const count=17800,drops=geometry(g,Array.from({length:count*4},rand),[4]);
  g.enable(g.DEPTH_TEST);
  return (s,field)=>{
    const scale=Math.min(1.5,devicePixelRatio,1536/innerWidth,960/innerHeight);
    const w=Math.round(innerWidth*scale),h=Math.round(innerHeight*scale);
    if(canvas.width!==w||canvas.height!==h){canvas.width=w;canvas.height=h;}
    shores.fill(0);
    s.map.near.forEach((a,i)=>shores.set([a.x-s.x,a.z-s.z,a.r,a.phase],4*i));
    surface(field);
    bubbles.deposit(s);
    g.viewport(0,0,w,h);
    target.begin(w,h);
    g.clear(g.COLOR_BUFFER_BIT|g.DEPTH_BUFFER_BIT);
    sky(s);g.bindVertexArray(null);g.drawArrays(g.TRIANGLES,0,3);
    drawLand(s);
    sea(s);g.bindVertexArray(water.vao);g.drawElements(g.TRIANGLES,indices.length,g.UNSIGNED_SHORT,0);
    body(s);figure();
    target.resolve();
    g.enable(g.BLEND);g.blendFuncSeparate(g.SRC_ALPHA,g.ONE_MINUS_SRC_ALPHA,g.ONE,g.ONE_MINUS_SRC_ALPHA);
    bubbles.draw(s);
    spray(s);g.bindVertexArray(drops.vao);g.drawArrays(g.POINTS,0,count);
    g.disable(g.BLEND);
  };
}
