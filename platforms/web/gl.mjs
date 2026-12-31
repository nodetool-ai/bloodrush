// WebGL 2 support for Blood hosts. Texture units and materials belong
// to the caller. No fixed shader names, game state or application globals.
export function link(gl, shared, vertex, fragment) {
  const p = gl.createProgram();
  try {
    for (const [type, source] of [[gl.VERTEX_SHADER, vertex], [gl.FRAGMENT_SHADER, fragment]]) {
      const shader = gl.createShader(type);
      gl.shaderSource(shader, shared + source);
      gl.compileShader(shader);
      if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) {
        const log = gl.getShaderInfoLog(shader);
        gl.deleteShader(shader);
        throw Error(log);
      }
      gl.attachShader(p, shader);
      gl.deleteShader(shader);
    }
    gl.linkProgram(p);
    if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw Error(gl.getProgramInfoLog(p));
    return p;
  } catch (error) {
    gl.deleteProgram(p);
    throw error;
  }
}

// A program is a callable pass. Only active uniforms are uploaded, letting
// high and low quality shaders share one object of parameters.
export function program(gl, vertex, fragment, units = {}) {
  const p = link(gl, '', vertex, fragment);
  gl.useProgram(p);
  const fields={};
  for(let i=0;i<gl.getProgramParameter(p,gl.ACTIVE_UNIFORMS);i++){
    const u=gl.getActiveUniform(p,i);
    const loc=gl.getUniformLocation(p,u.name);
    const name=u.name.split('[')[0];
    if(name in units) { gl.uniform1i(loc,units[name]); continue; }
    const setter={
      [gl.INT]: u.size===1 ? value=>gl.uniform1i(loc,value) : value=>gl.uniform1iv(loc,value),
      [gl.BOOL]: value=>gl.uniform1i(loc,+value),
      [gl.FLOAT]: u.size===1 ? value=>gl.uniform1f(loc,value) : value=>gl.uniform1fv(loc,value),
      [gl.FLOAT_VEC2]: value=>gl.uniform2fv(loc,value),
      [gl.FLOAT_VEC3]: value=>gl.uniform3fv(loc,value),
      [gl.FLOAT_VEC4]: value=>gl.uniform4fv(loc,value),
      [gl.FLOAT_MAT3]: value=>gl.uniformMatrix3fv(loc,false,value),
      [gl.FLOAT_MAT4]: value=>gl.uniformMatrix4fv(loc,false,value),
    }[u.type];
    if(!setter) throw Error('Unsupported uniform '+name);
    fields[name]=setter;
  }
  const bind=(values={})=>{
    gl.useProgram(p);
    for(const key of Object.keys(values)) fields[key]?.(values[key]);
  };
  bind.loc=name=>gl.getUniformLocation(p,name);
  bind.release=()=>gl.deleteProgram(p);
  return bind;
}

// Make a family of passes with the same coordinate system and frame data.
// Each material may add more texture units to the shared bindings.
export function scenePrograms(gl,shared,units,uniforms) {
  return (vertex,fragment,extra={})=>{
    const bind=program(gl,shared+vertex,shared+fragment,{...units,...extra});
    return Object.assign(state=>bind(uniforms(state)),bind);
  };
}

export async function shaderSource(url) {
  const response=await fetch(url);
  if(!response.ok)throw Error(`Cannot load shader ${url} (HTTP ${response.status})`);
  return response.text();
}

export function texture(gl, unit, filter=gl.LINEAR, repeat=false, target=gl.TEXTURE_2D) {
  const tex=gl.createTexture();
  gl.activeTexture(gl.TEXTURE0+unit);
  gl.bindTexture(target,tex);
  gl.texParameteri(target,gl.TEXTURE_MIN_FILTER,filter);
  gl.texParameteri(target,gl.TEXTURE_MAG_FILTER,filter===gl.NEAREST?filter:gl.LINEAR);
  gl.texParameteri(target,gl.TEXTURE_WRAP_S,repeat?gl.REPEAT:gl.CLAMP_TO_EDGE);
  gl.texParameteri(target,gl.TEXTURE_WRAP_T,repeat?gl.REPEAT:gl.CLAMP_TO_EDGE);
  return tex;
}

// GPU view of a simulation grid. Use 16-bit storage and upload f32 data
// directly from a fresh Wasm view on each tick.
export function floatTexture(gl,unit,width,height,channels=4) {
  const formats=[null,[gl.R16F,gl.RED],[gl.RG16F,gl.RG],[gl.RGB16F,gl.RGB],[gl.RGBA16F,gl.RGBA]];
  if(!formats[channels])throw RangeError('Expected 1 to 4 channels');
  const [internal,format]=formats[channels],t=gl.TEXTURE_2D;
  const tex=texture(gl,unit);
  gl.texStorage2D(t,1,internal,width,height);
  const upload=data=>{
    if(data.length!==width*height*channels)throw RangeError('Wrong grid size');
    gl.activeTexture(gl.TEXTURE0+unit);
    gl.bindTexture(t,tex);
    gl.texSubImage2D(t,0,0,0,width,height,format,gl.FLOAT,data);
  };
  upload.release=()=>gl.deleteTexture(tex);
  return upload;
}

export function imageTexture(gl,unit,source) {
  const layers=Array.isArray(source);
  const target=layers?gl.TEXTURE_2D_ARRAY:gl.TEXTURE_2D;
  const tex=texture(gl,unit,gl.LINEAR_MIPMAP_LINEAR,false,target);
  if(layers){
    const {width:w,height:h}=source[0];
    const levels=1+Math.floor(Math.log2(Math.max(w,h)));
    gl.texStorage3D(target,levels,gl.RGBA8,w,h,source.length);
    source.forEach((canvas,i)=>gl.texSubImage3D(target,0,0,0,i,w,h,1,gl.RGBA,gl.UNSIGNED_BYTE,canvas));
  } else gl.texImage2D(target,0,gl.RGBA8,gl.RGBA,gl.UNSIGNED_BYTE,source);
  gl.generateMipmap(target);
  const anis=gl.getExtension('EXT_texture_filter_anisotropic');
  if(anis) gl.texParameterf(target,anis.TEXTURE_MAX_ANISOTROPY_EXT,
    Math.min(4,gl.getParameter(anis.MAX_TEXTURE_MAX_ANISOTROPY_EXT)));
  return tex;
}

export function paletteTexture(gl,unit,slots) {
  const t=gl.TEXTURE_2D;
  const tex=texture(gl,unit,gl.NEAREST);
  gl.texStorage2D(t,1,gl.RGBA32F,4,slots);
  return {
    write(data) {
      if(data.length%16 || data.length>16*slots)throw RangeError('Invalid transform palette');
      gl.activeTexture(gl.TEXTURE0+unit);
      gl.bindTexture(t,tex);
      gl.texSubImage2D(t,0,0,0,4,data.length/16,gl.RGBA,gl.FLOAT,data);
    },
    release(){gl.deleteTexture(tex);}
  };
}

export function target(gl,w,h,{depth,color,blur=false}) {
  const depthOnly=color==null;
  const t=gl.TEXTURE_2D;
  const fbo=gl.createFramebuffer();
  gl.bindFramebuffer(gl.FRAMEBUFFER,fbo);
  const z = texture(gl,depth,depthOnly?gl.LINEAR:gl.NEAREST);
  gl.texStorage2D(t,1,gl.DEPTH_COMPONENT24,w,h);
  gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.DEPTH_ATTACHMENT,t,z,0);
  let rgb;
  if(depthOnly){
    gl.texParameteri(t,gl.TEXTURE_COMPARE_MODE,gl.COMPARE_REF_TO_TEXTURE);
    gl.texParameteri(t,gl.TEXTURE_COMPARE_FUNC,gl.LEQUAL);
    gl.drawBuffers([gl.NONE]); gl.readBuffer(gl.NONE);
  } else {
    rgb=texture(gl,color,blur?gl.LINEAR_MIPMAP_LINEAR:gl.LINEAR);
    gl.texStorage2D(t,blur?1+Math.floor(Math.log2(Math.max(w,h))):1,gl.RGBA8,w,h);
    gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,t,rgb,0);
  }
  if(gl.checkFramebufferStatus(gl.FRAMEBUFFER)!==gl.FRAMEBUFFER_COMPLETE) throw Error('Incomplete framebuffer');
  return {
    use() { gl.bindFramebuffer(gl.FRAMEBUFFER,fbo); gl.viewport(0,0,w,h); },
    bindDepth() { gl.activeTexture(gl.TEXTURE0+depth); gl.bindTexture(t,z); },
    mipmaps(){
      if(blur && rgb) {
        gl.activeTexture(gl.TEXTURE0+color);
        gl.bindTexture(t,rgb);
        gl.generateMipmap(t);
      }
    },
    release(){ gl.deleteFramebuffer(fbo);gl.deleteTexture(z); if(rgb)gl.deleteTexture(rgb); },
  };
}

// Normalized world-space planes of the actual (possibly shifted) lens.
export function planes(m) {
  const list=[];
  for(let i=0;i<3;i++)for(const s of [-1,1]) {
    const x=m[3]+s*m[i],y=m[7]+s*m[i+4],z=m[11]+s*m[i+8],t=m[15]+s*m[i+12];
    const inv=1/Math.hypot(x,y,z);
    list.push([x*inv,y*inv,z*inv,t*inv]);
  }
  return list;
}
export function visible(planes,center,radius) {
  for(const p of planes)if(p[0]*center[0]+p[1]*center[1]+p[2]*center[2]+p[3]<-radius)return false;
  return true;
}
// Static triangles are grouped in index order. Cull short runs together,
// then coalesce adjacent visible slices into one indexed draw.
export function chunks(vertices,indices,per,stride=12) {
  if(!Number.isInteger(per)||per<=0)throw RangeError('Invalid batch size');
  const list=[];
  for(let first=0;first<indices.length;first+=per){
    const end=Math.min(indices.length,first+per);
    let a=Infinity,b=a,c=a,d=-a,e=d,f=d;
    for(let i=first;i<end;i++){
      const k=indices[i]*stride, x=vertices[k], y=vertices[k+1], z=vertices[k+2];
      a=Math.min(a,x);b=Math.min(b,y);c=Math.min(c,z);
      d=Math.max(d,x);e=Math.max(e,y);f=Math.max(f,z);
    }
    list.push({first,end,center:[(a+d)/2,(b+e)/2,(c+f)/2],radius:Math.hypot(a-d,b-e,c-f)/2});
  }
  return list;
}

// Bind a stream of float attributes. Keep the VAO bound so callers can
// attach additional instance or element buffers before the first draw.
export function geometry(gl,values,widths) {
  const stride=widths.reduce((a,b)=>a+b,0);
  const vao=gl.createVertexArray();
  gl.bindVertexArray(vao);
  const buffer=gl.createBuffer();
  gl.bindBuffer(gl.ARRAY_BUFFER,buffer);
  gl.bufferData(gl.ARRAY_BUFFER,values instanceof Float32Array?values:new Float32Array(values),gl.STATIC_DRAW);
  let offset=0;
  widths.forEach((size,i)=>{
    gl.enableVertexAttribArray(i);
    gl.vertexAttribPointer(i,size,gl.FLOAT,false,stride*4,offset);
    offset+=size*4;
  });
  return {vao,buffer};
}

// Stable topology with new vertices every frame (e.g. CPU skinning).
// Pass a new revision to refresh the indices when connectivity changes.
export function streamMesh(gl,widths) {
  const {vao,buffer}=geometry(gl,[],widths);
  const elements=gl.createBuffer();
  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER,elements);
  let count=0,type=0,previous;
  function draw({vertices,indices},revision=0) {
    gl.bindVertexArray(vao);
    if(!count || revision!==previous || count!==indices.length) {
      count=indices.length;
      type=indices.BYTES_PER_ELEMENT===2?gl.UNSIGNED_SHORT:gl.UNSIGNED_INT;
      gl.bufferData(gl.ELEMENT_ARRAY_BUFFER,indices,gl.STATIC_DRAW);
      previous=revision;
    }
    gl.bindBuffer(gl.ARRAY_BUFFER,buffer);
    gl.bufferData(gl.ARRAY_BUFFER,vertices,gl.STREAM_DRAW);
    gl.drawElements(gl.TRIANGLES,count,type,0);
  }
  draw.release=()=>{
    gl.deleteBuffer(buffer);gl.deleteBuffer(elements);gl.deleteVertexArray(vao);
  };
  return draw;
}

// Default layout is render3d.IndexedMesh, with XYZ first for bounds.
export function upload(gl,{vertices,indices},batch=0,widths=[3,3,2,4]) {
  const stride=widths.reduce((a,b)=>a+b,0);
  const bytes=indices.BYTES_PER_ELEMENT;
  if(bytes!==2 && bytes!==4)throw Error('16 or 32 bit indices required');
  const type=bytes===2?gl.UNSIGNED_SHORT:gl.UNSIGNED_INT;
  const runs=batch?chunks(vertices,indices,batch*3,stride):[];
  const length=indices.length;
  const {vao,buffer:vertex}=geometry(gl,vertices,widths);
  const element=gl.createBuffer();
  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER,element);
  gl.bufferData(gl.ELEMENT_ARRAY_BUFFER,indices,gl.STATIC_DRAW);
  gl.bindVertexArray(null);
  return {
    triangles:length/3,
    draw(count=1) {
      gl.bindVertexArray(vao);
      gl.drawElementsInstanced(gl.TRIANGLES,length,type,0,count);
    },
    partial(planes){
      if(!runs.length){this.draw();return;}
      gl.bindVertexArray(vao);
      let start=-1,end=-1;
      for(const r of runs){
        if(visible(planes,r.center,r.radius)){
          if(start===-1)start=r.first;
          end=r.end;
        }else if(start>=0){
          gl.drawElements(gl.TRIANGLES,end-start,type,bytes*start);
          start=-1;
        }
      }
      if(start>=0)gl.drawElements(gl.TRIANGLES,end-start,type,bytes*start);
    },
    release(){
      gl.deleteBuffer(vertex); gl.deleteBuffer(element); gl.deleteVertexArray(vao);
    }
  };
}

// Tiled random samples for the fragment shader. No assets or network calls.
export function noiseTile(size,seed=341217) {
  const data = new Uint8Array(size*size*4);
  for(let i=0;i<data.length;i++) {
    seed=(Math.imul(seed,1664525)+1013904223)>>>0;
    data[i]=seed>>>24;
  }
  return data;
}

export function noiseTexture(gl,unit,size=256,seed=341217) {
  const t=gl.TEXTURE_2D;
  const tex=texture(gl,unit,gl.LINEAR_MIPMAP_LINEAR,true);
  gl.texImage2D(t,0,gl.RGBA8,size,size,0,gl.RGBA,gl.UNSIGNED_BYTE,noiseTile(size,seed));
  gl.generateMipmap(t);
  return tex;
}
