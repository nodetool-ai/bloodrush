import {geometry, shaderSource, texture} from "./gl.mjs";
import {randomStream} from "./water-texture.mjs";

// Tileable distances to the closest bubble and its neighbour. Mipmaps
// integrate the thin walls at grazing angles and far from the camera.
function cells(size){
  const rand=randomStream(456);
  const n=24,points=Float32Array.from({length:2*n*n},rand);
  const bytes=new Uint8ClampedArray(size*size*2);
  for(let y=0;y<size;y++)for(let x=0;x<size;x++){
    const u=n*(x+.5)/size,v=n*(y+.5)/size;
    const i=Math.floor(u),j=Math.floor(v);
    let a=10,b=10;
    for(let z=j-2;z<=j+2;z++)for(let k=i-2;k<=i+2;k++){
      const index=2*((z+n)%n*n+(k+n)%n);
      const dx=u-k-points[index],dz=v-z-points[index+1],d=dx*dx+dz*dz;
      if(d<a){b=a;a=d;}else if(d<b)b=d;
    }
    const at=2*(x+y*size);
    bytes[at]=255*Math.exp(-10*(Math.sqrt(b)-Math.sqrt(a)));
    bytes[at+1]=Math.sqrt(a)*270;
  }
  return new Uint8Array(bytes.buffer);
}

// A surface film and airborne beads from the same eight-float particle stream.
// The shader library supplies grain and project(). The caller maps patchData
// and life to vec3 loc and float lensPixels, and linearises depth z in metres.
export async function whitewater(g,program,foam,{
    position, viewDepth = "viewDepth(z)", centre = [0,0], size = 1024,
    filmUnit = 4, bubbleUnit = 5, depthUnit = 2,
    source = new URL("./foam.glsl",import.meta.url)
}) {
  if(!position || !(size>0) || !Number.isInteger(size))throw Error("Invalid whitewater options");
  const origin="vec2("+centre.map(n=>n.toFixed(7)).join(",")+")";
  const shader="const vec2 patchCentre="+origin+";\n"+await shaderSource(source);
  const stream=geometry(g,[],[4,4]);
  const fb=g.createFramebuffer();
  const film=texture(g,filmUnit);
  g.texStorage2D(g.TEXTURE_2D,1,g.RGBA8,size,size);
  g.bindFramebuffer(g.FRAMEBUFFER,fb);
  g.framebufferTexture2D(g.FRAMEBUFFER,g.COLOR_ATTACHMENT0,g.TEXTURE_2D,film,0);
  if(g.checkFramebufferStatus(g.FRAMEBUFFER)!==g.FRAMEBUFFER_COMPLETE)
    throw Error("Unable to allocate the foam layer");
  g.bindFramebuffer(g.FRAMEBUFFER,null);
  const walls=texture(g,bubbleUnit,g.LINEAR_MIPMAP_LINEAR,true);
  g.texImage2D(g.TEXTURE_2D,0,g.RG8,512,512,0,g.RG,g.UNSIGNED_BYTE,cells(512));
  g.generateMipmap(g.TEXTURE_2D);
  const deposit=program(`
  layout(location=0) in vec4 patchData; // two surface coordinates, diameter, opacity
  layout(location=1) in vec4 life; // seed, lift, normalized age, vertical speed
  out vec4 details;
  void main(){
    gl_Position=vec4((patchData.xy-${origin})/16.,0.,1.);
    gl_PointSize=max(1.,patchData.z*${(size/32).toFixed(7)});
    float contact=1.-smoothstep(.01,.12,life.y);
    details=vec4(life.x,life.z,patchData.w*contact,patchData.z);
  }`,`
  in vec4 details;
  out vec4 color;
  void main(){
    vec2 p=gl_PointCoord*2.-1.;
    p.y=-p.y;
    vec2 uv=vec2(details.x,fract(details.x*37.))+.16*p+details.y*.069;
    vec4 n=textureLod(grain,uv,1.);
    float d=length(p+.26*(n.rg-.5));
    float a=details.z*(1.-smoothstep(.18,1.,d))*
            smoothstep(.16,.71,n.b+.39*(n.a-.5));
    color=vec4(a,a*(1.-details.y),a*details.x,a);
  }`);
  const flecks=program(`
  layout(location=0) in vec4 patchData;
  layout(location=1) in vec4 life;
  out vec4 details;
  void main(){
    bool flying=life.y>.002;
    bool bead=gl_InstanceID>0;
    if(patchData.w<.04||(!flying && (bead||life.z>.76))){
      gl_Position=vec4(2.,2.,2.,1.);gl_PointSize=1.;return;
    }
    ${position}
    // Tumble a little head of aerated water on top of each patch. Smaller
    // beads separate from the jet as it rises, then rejoin the surface.
    float size=min(.24,patchData.z*(.32+.34*life.x));
    float alpha=.69*(1.-smoothstep(.15,.77,life.z));
    if(flying){
      size=min(.105,size*.62)/(1.+.21*abs(life.w));
      alpha=.63+.36*life.x;
    }
    if(bead){
      vec3 r=fract(life.x*vec3(127.1,311.7,546.8)+float(gl_InstanceID)*vec3(.71,.49,.35));
      loc+=sqrt(life.y)*(r-.5)*vec3(.81,.51,.73);
      size=.004+.018*r.z;
      alpha=.97;
    }
    gl_Position=project(loc);
    alpha*=patchData.w*smoothstep(.55,1.58,gl_Position.w);
    details=vec4(life.x,life.z,alpha,max(.012,.45*size));
    gl_PointSize=clamp(size*lensPixels/max(.1,gl_Position.w),1.,48.);
  }`,`
  uniform sampler2D opaqueDepth;
  in vec4 details;
  out vec4 color;
  void main(){
    float z=texelFetch(opaqueDepth,ivec2(gl_FragCoord.xy),0).r;
    float gap=${viewDepth}-1./gl_FragCoord.w;
    vec2 p=gl_PointCoord*2.-1.;
    vec2 uv=vec2(details.x,details.y*.14)+p*.18;
    vec4 n=texture(grain,uv);
    vec4 fine=texture(grain,uv*3.1+n.rg*.07);
    float d=length(p+.39*(n.rg-.5));
    float a=details.z*(1.-smoothstep(.22,1.,d))*smoothstep(0.,details.w,gap);
    float bubbles=n.b+.64*(fine.b-.5)+.37*(n.a-.5);
    a*=smoothstep(.19,.62,bubbles);
    float light=clamp(.56+.72*(bubbles-.31)-.26*p.y,0.,1.);
    color=vec4(mix(vec3(.39,.66,.72),vec3(.99,1.,.985),light),a);
  }`,{opaqueDepth:depthUnit});
  let previous,count=0;
  return {
    shader,
    units:{foamField:filmUnit,bubbleWalls:bubbleUnit},
    release(){
      g.deleteFramebuffer(fb);
      g.deleteTexture(walls);g.deleteTexture(film);
      g.deleteBuffer(stream.buffer);g.deleteVertexArray(stream.vao);
      deposit.release();flecks.release();
    },
    deposit(s,tick=s.time){
      if(tick!==undefined && previous===tick)return;
      const data=foam();
      if(data.length%8)throw RangeError("Invalid whitewater particle stream");
      previous=tick;
      count=data.length/8;
      g.bindBuffer(g.ARRAY_BUFFER,stream.buffer);
      g.bufferData(g.ARRAY_BUFFER,data,g.STREAM_DRAW);
      g.bindFramebuffer(g.FRAMEBUFFER,fb);
      g.viewport(0,0,size,size);
      g.clearBufferfv(g.COLOR,0,[0,0,0,0]);
      g.disable(g.DEPTH_TEST);
      g.enable(g.BLEND);
      g.blendFunc(g.ONE,g.ONE_MINUS_SRC_ALPHA);
      deposit(s);
      g.bindVertexArray(stream.vao);
      g.drawArrays(g.POINTS,0,count);
      g.disable(g.BLEND);
      g.enable(g.DEPTH_TEST);
      g.bindFramebuffer(g.FRAMEBUFFER,null);
    },
    draw(s){
      flecks(s);
      g.bindVertexArray(stream.vao);
      g.drawArraysInstanced(g.POINTS,0,count,4);
    }
  };
}
